// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnNavWorld.h"



FTcnLandingResult FTcnNavWorld::ReserveLanding(
	const FTcnLandingQuery& Query,
	int64 RequestId)
{
	FTcnLandingResult Failure;
	if (RequestId <= 0 || LastLandingSerial == MAX_int64)
	{
		Failure.Reason = ETcnLandingReason::LR_InvalidRequest;
		return Failure;
	}
	for (const FReservedLanding& Existing : ReservedLandings)
	{
		if (Existing.RequestId == RequestId)
		{
			Failure.Reason = ETcnLandingReason::LR_DuplicateRequest;
			return Failure;
		}
	}
	// 不接收先前查询时的有效标志；按实际申请顺序再次查找合法点。
	FTcnLandingResult Result = QueryLanding(Query);
	if (!Result.bSuccess)
	{
		return Result;
	}

	FReservedLanding& Landing = ReservedLandings.AddDefaulted_GetRef();
	Landing.Handle.Serial = ++LastLandingSerial;
	Landing.Handle.Scope = PathMap.GetSimulationId();
	Landing.RequestId = RequestId;
	Landing.Center = FVector2D(Result.Location);
	Landing.Radius = Query.CollisionRadius;
	const double CellSize = PathMap.GetCellSize();
	const int32 MinX = PathMap.WorldToGridX(Landing.Center.X - Landing.Radius);
	const int32 MinY = PathMap.WorldToGridY(Landing.Center.Y - Landing.Radius);
	const int32 MaxX = PathMap.WorldToGridX(Landing.Center.X + Landing.Radius);
	const int32 MaxY = PathMap.WorldToGridY(Landing.Center.Y + Landing.Radius);
	for (int32 Y = MinY; Y <= MaxY; ++Y)
	{
		for (int32 X = MinX; X <= MaxX; ++X)
		{
			// 格号只是查询索引。相交检验仍以完整圆为准，角点或边缘相切不占相邻格。
			const FVector2D Closest(
				FMath::Clamp(Landing.Center.X, X * CellSize, (X + 1) * CellSize),
				FMath::Clamp(Landing.Center.Y, Y * CellSize, (Y + 1) * CellSize));
			const double Epsilon = FMath::Min(UE_DOUBLE_SMALL_NUMBER, Landing.Radius * 1.e-9);
			if ((Closest - Landing.Center).SizeSquared() < FMath::Square(Landing.Radius - Epsilon))
			{
				Landing.Cells.Add(Y * PathMap.GetWidth() + X);
			}
		}
	}
	PathMap.ChangeLandingCoverage(Landing.Cells, true);
	Diagnostics.LandingReservationCount = ReservedLandings.Num();
	Result.Reservation = Landing.Handle;
	return Result;
}

int32 FTcnNavWorld::FindLandingIndex(FTcnLandingHandle Handle) const
{
	if (!Handle.IsValid() || Handle.Scope != PathMap.GetSimulationId())
	{
		return INDEX_NONE;
	}
	return ReservedLandings.IndexOfByPredicate([Handle](const FReservedLanding& Entry)
	{
		return Entry.Handle.Serial == Handle.Serial;
	});
}

bool FTcnNavWorld::IsLandingReservationValid(
	FTcnLandingHandle Reservation,
	int64 RequestId) const
{
	const int32 Index = FindLandingIndex(Reservation);
	return Index != INDEX_NONE && ReservedLandings[Index].RequestId == RequestId;
}

void FTcnNavWorld::AppendLandingReservations(FTcnCellInfo& Cell) const
{
	const int32 Idx = Cell.Cell.Y * PathMap.GetWidth() + Cell.Cell.X;
	for (const FReservedLanding& Landing : ReservedLandings)
	{
		if (Landing.Cells.Contains(Idx))
		{
			Cell.LandingReservations.Add(Landing.Handle);
		}
	}
}

void FTcnNavWorld::ReleaseLanding(int32 Index)
{
	PathMap.ChangeLandingCoverage(ReservedLandings[Index].Cells, false);
	ReservedLandings.RemoveAt(Index, 1, EAllowShrinking::No);
	Diagnostics.LandingReservationCount = ReservedLandings.Num();
}

void FTcnNavWorld::ReleaseInvalidLandings()
{
	for (int32 Index = ReservedLandings.Num() - 1; Index >= 0; --Index)
	{
		const FReservedLanding& Landing = ReservedLandings[Index];
		FTcnLandingQuery Query;
		Query.DesiredLocation = FVector(Landing.Center, 0.0);
		Query.CollisionRadius = Landing.Radius;
		if (!FindLanding(Query, Landing.Handle.Serial).bSuccess)
		{
			ReleaseLanding(Index);
		}
	}
}

FTcnLandingResult FTcnNavWorld::CancelLanding(
	FTcnLandingHandle Reservation,
	int64 RequestId)
{
	FTcnLandingResult Result;
	const int32 Index = FindLandingIndex(Reservation);
	if (Index == INDEX_NONE)
	{
		Result.Reason = ETcnLandingReason::LR_InvalidReservation;
		return Result;
	}
	const FReservedLanding& Landing = ReservedLandings[Index];
	if (Landing.RequestId != RequestId)
	{
		Result.Reason = ETcnLandingReason::LR_WrongOwner;
		return Result;
	}
	const FVector2D Center = Landing.Center;
	ReleaseLanding(Index);
	Result.bSuccess = true;
	Result.Reason = ETcnLandingReason::LR_Success;
	Result.Location = FVector(Center, StaticProvider
		? StaticProvider->SampleSurfaceHeightZ(Center.X, Center.Y) : Config.BoardOriginZ);
	return Result;
}

FTcnLandingResult FTcnNavWorld::CommitLanding(
	FTcnLandingHandle Reservation,
	int64 RequestId,
	const FTcnUnitSpawnParams& Spawn)
{
	FTcnLandingResult Result;
	const int32 Index = FindLandingIndex(Reservation);
	if (Index == INDEX_NONE)
	{
		Result.Reason = ETcnLandingReason::LR_InvalidReservation;
		return Result;
	}
	const FReservedLanding& Landing = ReservedLandings[Index];
	if (Landing.RequestId != RequestId)
	{
		// 其他请求不能代为提交，也不能因此释放持有人的有效预留。
		Result.Reason = ETcnLandingReason::LR_WrongOwner;
		return Result;
	}

	FTcnLandingQuery Query;
	Query.DesiredLocation = FVector(Landing.Center, 0.0);
	Query.CollisionRadius = Landing.Radius;
	Result = FindLanding(Query, Landing.Handle.Serial);
	// 以下为同一次同步提交。身份已匹配，本次结果无论成败都消费原凭据。
	ReleaseLanding(Index);
	if (!Result.bSuccess)
	{
		return Result;
	}
	FTcnUnitSpawnParams Actual = Spawn;
	Actual.X = Result.Location.X;
	Actual.Y = Result.Location.Y;
	if (Actual.CollisionRadius == Query.CollisionRadius)
	{
		Result.Unit = RegisterUnit(Actual);
	}
	if (!Result.Unit.IsValid())
	{
		Result = FTcnLandingResult{};
		Result.Reason = ETcnLandingReason::LR_InvalidRequest;
	}
	return Result;
}

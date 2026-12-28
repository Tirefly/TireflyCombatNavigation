// Copyright Tirefly. All Rights Reserved.

#include "Subsystem/TcnNavSubsystem.h"



namespace
{
	// 将选点条件转换到内核平面，不将输入高度混入地面高度。
	FTcnLandingQuery TcnLandingToLocal(
		const FTcnBoardTransform& Board,
		const FTcnLandingQuery& Query)
	{
		FTcnLandingQuery Local = Query;
		Local.DesiredLocation = FVector(Board.ToLocalXY(FVector2D(Query.DesiredLocation)), 0.0);
		if (Query.Mode == ETcnLandingMode::LM_Shorten)
		{
			Local.DirectionOrigin = FVector(Board.ToLocalXY(FVector2D(Query.DirectionOrigin)), 0.0);
		}
		return Local;
	}

	// 成功结果只有水平位置需要转换，内核已经返回世界高度。
	FTcnLandingResult TcnLandingToWorld(
		const FTcnBoardTransform& Board,
		FTcnLandingResult Result)
	{
		if (Result.bSuccess)
		{
			Result.Location = Board.AtHeight(FVector2D(Result.Location), Result.Location.Z);
		}
		return Result;
	}

	// 返回无效或跨世界凭据的拒绝原因，调用方不应操作其他世界中的任何记录。
	FTcnLandingResult TcnWrongLandingWorld(FTcnLandingHandle Handle)
	{
		FTcnLandingResult Failure;
		Failure.Reason = Handle.IsValid() ? ETcnLandingReason::LR_WrongOwner : ETcnLandingReason::LR_InvalidReservation;
		return Failure;
	}
}



FTcnLandingResult UTcnNavSubsystem::QueryLanding(
	FTcnNavWorldHandle WorldHandle,
	const FTcnLandingQuery& Query) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return {};
	}
	const FTcnLandingQuery Local = TcnLandingToLocal(Managed->Board, Query);
	return TcnLandingToWorld(Managed->Board, Managed->KernelWorld.QueryLanding(Local));
}

FTcnLandingResult UTcnNavSubsystem::ReserveLanding(
	FTcnNavWorldHandle WorldHandle,
	const FTcnLandingQuery& Query,
	int64 RequestId)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return {};
	}
	const FTcnLandingQuery Local = TcnLandingToLocal(Managed->Board, Query);
	FTcnLandingResult Result = Managed->KernelWorld.ReserveLanding(Local, RequestId);
	if (Result.bSuccess)
	{
		Result.Reservation.World = WorldHandle;
	}
	return TcnLandingToWorld(Managed->Board, Result);
}

FTcnLandingResult UTcnNavSubsystem::CommitLanding(
	FTcnNavWorldHandle WorldHandle,
	FTcnLandingHandle Reservation,
	int64 RequestId,
	const FTcnUnitSpawnParams& Spawn)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return {};
	}
	if (Reservation.World != WorldHandle)
	{
		return TcnWrongLandingWorld(Reservation);
	}

	FTcnUnitSpawnParams Local = Spawn;
	Local.Facing -= Managed->Board.YawRadians;
	FTcnLandingResult Result = Managed->KernelWorld.CommitLanding(Reservation, RequestId, Local);
	if (Result.bSuccess)
	{
		// 本次已经完成唯一登记，只建立插值起点，不再从普通注册入口重复创建单位。
		FTcnUnitNavSnapshot Snap;
		Managed->KernelWorld.GetUnitSnapshot(Result.Unit, Snap);
		Managed->PrevPoses.Add(Result.Unit.Index, FPrevUnitPose{ Snap.X, Snap.Y, Snap.Z, Snap.Facing });
	}
	return TcnLandingToWorld(Managed->Board, Result);
}

FTcnLandingResult UTcnNavSubsystem::CancelLanding(
	FTcnNavWorldHandle WorldHandle,
	FTcnLandingHandle Reservation,
	int64 RequestId)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return {};
	}
	if (Reservation.World != WorldHandle)
	{
		return TcnWrongLandingWorld(Reservation);
	}
	return TcnLandingToWorld(Managed->Board, Managed->KernelWorld.CancelLanding(Reservation, RequestId));
}

bool UTcnNavSubsystem::IsLandingReservationValid(
	FTcnNavWorldHandle WorldHandle,
	FTcnLandingHandle Reservation,
	int64 RequestId) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	return Managed && Reservation.World == WorldHandle &&
		Managed->KernelWorld.IsLandingReservationValid(Reservation, RequestId);
}

// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnNavWorld.h"
#include "Core/TcnLandingSearch.h"



namespace
{
	// 返回禁止落位的具体静态层，读取真实导航阻挡，不用离散单位档位替代申请半径。
	ETcnLandingReason TcnLandingBlocker(
		const FTcnPathMap& Map,
		FIntPoint Cell)
	{
		if (!Map.IsCellStaticBlocked(Cell.X, Cell.Y))
		{
			return ETcnLandingReason::LR_Success;
		}
		FTcnCellInfo Info;
		Map.ReadCellLayers(Cell, {}, Info);
		if (Info.bTerrainBlocked)
		{
			return ETcnLandingReason::LR_Terrain;
		}
		return Info.bStaticBlocked ? ETcnLandingReason::LR_StaticObstacle : ETcnLandingReason::LR_DynamicWall;
	}

	// 同一行连续的相同阻挡合并成矩形，减小求交规模。
	/**
	 * @param Map 当前路径图
	 * @param Low 搜索区域左下角，已外扩碰撞半径
	 * @param High 搜索区域右上角，已外扩碰撞半径
	 * @param Search 本次选点的局部几何
	 */
	void TcnCollectLandingTerrain(
		const FTcnPathMap& Map,
		FVector2D Low,
		FVector2D High,
		FTcnLandingSearch& Search)
	{
		const int32 X0 = Map.WorldToGridX(FMath::Clamp(Low.X, 0.0, Map.GetWorldWidth()));
		const int32 Y0 = Map.WorldToGridY(FMath::Clamp(Low.Y, 0.0, Map.GetWorldHeight()));
		const int32 X1 = Map.WorldToGridX(FMath::Clamp(High.X, 0.0, Map.GetWorldWidth()));
		const int32 Y1 = Map.WorldToGridY(FMath::Clamp(High.Y, 0.0, Map.GetWorldHeight()));
		const double Size = Map.GetCellSize();
		for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			int32 Start = X0;
			ETcnLandingReason Reason = ETcnLandingReason::LR_Success;
			for (int32 X = X0; X <= X1 + 1; ++X)
			{
				const ETcnLandingReason Next = X > X1
					? ETcnLandingReason::LR_Success : TcnLandingBlocker(Map, FIntPoint(X, Y));
				if (Reason == Next)
				{
					continue;
				}
				if (Reason != ETcnLandingReason::LR_Success)
				{
					const FVector2D Min(Start * Size, Y * Size);
					const FVector2D Max(FMath::Min(X * Size, Map.GetWorldWidth()),
						FMath::Min((Y + 1) * Size, Map.GetWorldHeight()));
					Search.Block(Min, Max, 0.0, Reason);
				}
				Start = X;
				Reason = Next;
			}
		}
	}
}



FTcnLandingResult FTcnNavWorld::QueryLanding(const FTcnLandingQuery& Query) const
{
	return FindLanding(Query, 0);
}

FTcnLandingResult FTcnNavWorld::FindLanding(
	const FTcnLandingQuery& Query,
	int64 IgnoreSerial) const
{
	FTcnLandingResult Result;
	if (Config.PhysicalSize.IsZero())
	{
		return Result;
	}
	Result.Reason = ETcnLandingReason::LR_InvalidRequest;
	const double Radius = Query.CollisionRadius;
	const FVector2D Desired(Query.DesiredLocation);
	const bool bNearby = Query.Mode == ETcnLandingMode::LM_Nearby;
	const bool bShorten = Query.Mode == ETcnLandingMode::LM_Shorten;
	if ((!bNearby && !bShorten && Query.Mode != ETcnLandingMode::LM_Exact) ||
		!FMath::IsFinite(Radius) || Radius <= 0.0 || Desired.ContainsNaN() ||
		(bShorten && FVector2D(Query.DirectionOrigin).ContainsNaN()) ||
		(bNearby && (!FMath::IsFinite(Query.SearchRadius) || Query.SearchRadius < 0.0)))
	{
		return Result;
	}
	if (Radius * 2.0 > FMath::Min(Config.PhysicalSize.X, Config.PhysicalSize.Y))
	{
		Result.Reason = ETcnLandingReason::LR_OutsideBounds;
		return Result;
	}

	const FVector2D Origin = bShorten ? FVector2D(Query.DirectionOrigin) : Desired;
	const double Extent = Radius + (bNearby ? Query.SearchRadius : 0.0);
	const FVector2D Pad(Extent, Extent);
	const FVector2D Low = Desired.ComponentMin(Origin) - Pad;
	const FVector2D High = Desired.ComponentMax(Origin) + Pad;
	if (Low.ContainsNaN() || High.ContainsNaN() || !FMath::IsFinite((Origin - Desired).SizeSquared()))
	{
		return Result;
	}

	FTcnLandingSearch Search(Config.PhysicalSize, Radius);
	TcnCollectLandingTerrain(PathMap, Low, High, Search);
	auto AddCircle = [&](FVector2D Center, double OtherRadius, ETcnLandingReason Reason)
	{
		if (Center.X + OtherRadius >= Low.X && Center.X - OtherRadius <= High.X &&
			Center.Y + OtherRadius >= Low.Y && Center.Y - OtherRadius <= High.Y)
		{
			Search.Block(Center, Center, OtherRadius, Reason);
		}
	};
	for (const FTcnUnitRecord& Unit : Units)
	{
		if (!Unit.bActive)
		{
			continue;
		}
		if (Unit.ForcedMotion.bActive && Unit.ForcedMotion.bReserved)
		{
			const FVector2D Landing(Unit.ForcedMotion.EndX, Unit.ForcedMotion.EndY);
			AddCircle(Landing, Unit.CollisionRadius, ETcnLandingReason::LR_Reserved);
		}
		else
		{
			AddCircle(FVector2D(Unit.X, Unit.Y), Unit.CollisionRadius, ETcnLandingReason::LR_Occupied);
		}
	}
	for (const FReservedLanding& Landing : ReservedLandings)
	{
		if (Landing.Handle.Serial != IgnoreSerial)
		{
			AddCircle(Landing.Center, Landing.Radius, ETcnLandingReason::LR_Reserved);
		}
	}

	FVector2D Actual = Desired;
	Result.Reason = Search.Check(Actual);
	if (Result.Reason != ETcnLandingReason::LR_Success)
	{
		if (Query.Mode == ETcnLandingMode::LM_Exact)
		{
			return Result;
		}
		const bool bFound = Search.Find(Query, Actual);
		if (!bFound)
		{
			Result.Reason = ETcnLandingReason::LR_NoLocation;
			return Result;
		}
	}
	Result.Location = FVector(Actual, StaticProvider
		? StaticProvider->SampleSurfaceHeightZ(Actual.X, Actual.Y) : Config.BoardOriginZ);
	Result.Reason = ETcnLandingReason::LR_Success;
	Result.bSuccess = true;
	return Result;
}

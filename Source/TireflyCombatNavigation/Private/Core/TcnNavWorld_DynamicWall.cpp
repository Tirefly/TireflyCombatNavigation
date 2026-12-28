// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnNavWorld.h"

FTcnDynamicWallHandle FTcnNavWorld::AddDynamicWall(const FTcnDynamicWallParams& Params)
{
	const FTcnDynamicWallHandle Handle = PathMap.AddDynamicWall(Params);
	if (!Handle.IsValid())
	{
		return Handle;
	}
	ResolveDynamicWallPlacement(Handle);
	ReleaseInvalidLandings();
	return Handle;
}

bool FTcnNavWorld::RemoveDynamicWall(FTcnDynamicWallHandle Handle)
{
	if (!PathMap.RemoveDynamicWall(Handle))
	{
		return false;
	}
	for (FTcnUnitRecord& Unit : Units)
	{
		if (!Unit.bActive || Unit.ForcedMotion.bActive)
		{
			continue;
		}
		Unit.LocalRepathCooldown = 0;
		Unit.MacroPath.Reset();
	}
	return true;
}

void FTcnNavWorld::UpdateDynamicWalls()
{
	const TArray<FTcnDynamicWallRecord>& WallRecords = PathMap.GetDynamicWallRecords();
	if (WallRecords.Num() == 0)
	{
		return;
	}

	TArray<FTcnDynamicWallHandle> ExpiredHandles;
	for (int32 Index = 0; Index < WallRecords.Num(); ++Index)
	{
		const FTcnDynamicWallRecord& Wall = WallRecords[Index];
		if (!Wall.bActive || Wall.Duration <= 0.0)
		{
			continue;
		}
		FTcnDynamicWallHandle Handle{ static_cast<uint32>(Index), Wall.Generation, PathMap.GetSimulationId() };
		if (FTcnDynamicWallRecord* MutableWall = PathMap.GetDynamicWallMutable(Handle))
		{
			MutableWall->Remaining -= TcnConstants::LogicDt;
			if (MutableWall->Remaining <= 0.0)
			{
				ExpiredHandles.Add(Handle);
			}
		}
	}

	if (ExpiredHandles.Num() > 0)
	{
		for (const FTcnDynamicWallHandle& Handle : ExpiredHandles)
		{
			PathMap.RemoveDynamicWall(Handle);
		}
		for (FTcnUnitRecord& Unit : Units)
		{
			if (!Unit.bActive || Unit.ForcedMotion.bActive)
			{
				continue;
			}
			Unit.LocalRepathCooldown = 0;
			Unit.MacroPath.Reset();
		}
	}
}

bool FTcnNavWorld::IsPointInsideWall(
	const FTcnDynamicWallRecord& Wall,
	double WorldX,
	double WorldY,
	double ExtraRadius) const
{
	const int32 Gx = PathMap.WorldToGridX(WorldX);
	const int32 Gy = PathMap.WorldToGridY(WorldY);
	if (PathMap.IsCellStaticBlocked(Gx, Gy))
	{
		return true;
	}
	const double Dx = WorldX - Wall.CenterX;
	const double Dy = WorldY - Wall.CenterY;
	const double ProjN = FMath::Abs(Dx * Wall.NormalX + Dy * Wall.NormalY);
	const double ProjT = FMath::Abs(Dx * Wall.TangentX + Dy * Wall.TangentY);
	return (ProjN <= Wall.Thickness * 0.5 + ExtraRadius) && (ProjT <= Wall.Length * 0.5 + ExtraRadius);
}

void FTcnNavWorld::ResolveDynamicWallPlacement(FTcnDynamicWallHandle WallHandle)
{
	const FTcnDynamicWallRecord* WallPtr = PathMap.GetDynamicWall(WallHandle);
	if (!WallPtr)
	{
		return;
	}
	const FTcnDynamicWallRecord Wall = *WallPtr;

	const int32 PadMinX = FMath::Max(0, Wall.MinX - 1);
	const int32 PadMaxX = FMath::Min(PathMap.GetWidth() - 1, Wall.MaxX + 1);
	const int32 PadMinY = FMath::Max(0, Wall.MinY - 1);
	const int32 PadMaxY = FMath::Min(PathMap.GetHeight() - 1, Wall.MaxY + 1);

	auto HitsWallBox = [this, PadMinX, PadMaxX, PadMinY, PadMaxY](const TArray<FTcnWaypoint2D>& Pts) -> bool
	{
		for (const FTcnWaypoint2D& Pt : Pts)
		{
			const int32 Px = PathMap.WorldToGridX(Pt.X);
			const int32 Py = PathMap.WorldToGridY(Pt.Y);
			if (Px >= PadMinX && Px <= PadMaxX && Py >= PadMinY && Py <= PadMaxY)
			{
				return true;
			}
		}
		return false;
	};

	TArray<FTcnUnitHandle> DisplacedUnits;

	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		FTcnUnitRecord& Other = Units[Index];
		if (!Other.bActive)
		{
			continue;
		}
		const uint32 OtherIdx = static_cast<uint32>(Index);

		// 1. 半空强制位移单位：落点被新墙覆盖时立刻重投影至墙外最近安全空位
		if (Other.ForcedMotion.bActive)
		{
			FTcnForcedMotionState& Fm = Other.ForcedMotion;
			if (IsPointInsideWall(Wall, Fm.EndX, Fm.EndY, Other.CollisionRadius * 0.45))
			{
				const double Dx = Fm.EndX - Wall.CenterX;
				const double Dy = Fm.EndY - Wall.CenterY;
				const double Side = ((Dx * Wall.NormalX + Dy * Wall.NormalY) >= 0.0) ? 1.0 : -1.0;
				const double OutDist = Wall.Thickness * 0.5 + Other.CollisionRadius * 0.65 + 20.0;
				const double ProjT = Dx * Wall.TangentX + Dy * Wall.TangentY;
				const double Cand1X = Wall.CenterX + Wall.NormalX * Side * OutDist + Wall.TangentX * ProjT;
				const double Cand1Y = Wall.CenterY + Wall.NormalY * Side * OutDist + Wall.TangentY * ProjT;
				const double Cand2X = Wall.CenterX - Wall.NormalX * Side * OutDist + Wall.TangentX * ProjT;
				const double Cand2Y = Wall.CenterY - Wall.NormalY * Side * OutDist + Wall.TangentY * ProjT;
				double SafeX = 0.0;
				double SafeY = 0.0;
				if (FindNearestFreeLandingPos(OtherIdx, Cand1X, Cand1Y, MAX_uint32, 7, SafeX, SafeY)
					|| FindNearestFreeLandingPos(OtherIdx, Cand2X, Cand2Y, MAX_uint32, 7, SafeX, SafeY))
				{
					Fm.EndX = SafeX;
					Fm.EndY = SafeY;
					if (Other.FootprintId != INDEX_NONE)
					{
						PathMap.ReserveUnitFootprintAt(Other.FootprintId, SafeX, SafeY, Other.CollisionRadius);
					}
				}
			}
			continue;
		}

		// 2. 地面单位重叠检测：平滑推开至法线外侧安全空位
		const double RSafe = Other.CollisionRadius * 0.45;
		const int32 Gx = PathMap.WorldToGridX(Other.X);
		const int32 Gy = PathMap.WorldToGridY(Other.Y);
		bool bOverlapped = PathMap.IsCellStaticBlocked(Gx, Gy) || IsPointInsideWall(Wall, Other.X, Other.Y, RSafe);
		if (!bOverlapped)
		{
			const double Offsets[4][2] = { { -RSafe, 0.0 }, { RSafe, 0.0 }, { 0.0, -RSafe }, { 0.0, RSafe } };
			for (int32 K = 0; K < 4; ++K)
			{
				if (PathMap.IsCellStaticBlocked(
					PathMap.WorldToGridX(Other.X + Offsets[K][0]),
					PathMap.WorldToGridY(Other.Y + Offsets[K][1])))
				{
					bOverlapped = true;
					break;
				}
			}
		}

		if (bOverlapped)
		{
			const double Dx = Other.X - Wall.CenterX;
			const double Dy = Other.Y - Wall.CenterY;
			const double ProjN = Dx * Wall.NormalX + Dy * Wall.NormalY;
			const double ProjT = Dx * Wall.TangentX + Dy * Wall.TangentY;
			double Side = 1.0;
			if (FMath::Abs(ProjN) > TcnConstants::WallCenterlineEps)
			{
				Side = (ProjN >= 0.0) ? 1.0 : -1.0;
			}
			else
			{
				const bool bSameCoop = (Wall.CooperationGroupId != 0u) && (Other.CooperationGroupId == Wall.CooperationGroupId);
				Side = bSameCoop ? -1.0 : 1.0;
			}

			const double OutDist = Wall.Thickness * 0.5 + Other.CollisionRadius * 0.65 + 22.0;
			const double Cand1X = Wall.CenterX + Wall.NormalX * Side * OutDist + Wall.TangentX * ProjT;
			const double Cand1Y = Wall.CenterY + Wall.NormalY * Side * OutDist + Wall.TangentY * ProjT;
			const double Cand2X = Wall.CenterX - Wall.NormalX * Side * OutDist + Wall.TangentX * ProjT;
			const double Cand2Y = Wall.CenterY - Wall.NormalY * Side * OutDist + Wall.TangentY * ProjT;
			double SafeX = 0.0;
			double SafeY = 0.0;
			if (FindNearestFreeLandingPos(OtherIdx, Cand1X, Cand1Y, MAX_uint32, 7, SafeX, SafeY)
				|| FindNearestFreeLandingPos(OtherIdx, Cand2X, Cand2Y, MAX_uint32, 7, SafeX, SafeY))
			{
				FTcnForcedMotionState PushMotion;
				PushMotion.Kind = ETcnForcedMotionKind::WallPush;
				PushMotion.StartX = Other.X;
				PushMotion.StartY = Other.Y;
				PushMotion.EndX = SafeX;
				PushMotion.EndY = SafeY;
				PushMotion.Elapsed = 0.0;
				PushMotion.Duration = TcnConstants::WallPushDuration;
				PushMotion.ArcHeight = 6.0;
				StartForcedMotionInternal(OtherIdx, PushMotion);
				DisplacedUnits.Add(MakeHandle(OtherIdx));
				continue;
			}
		}

		// 3. 路径穿过墙体 AABB（±1 格）的单位立即清空路径缓存
		if ((Other.LocalPath.Num() > 0 && HitsWallBox(Other.LocalPath))
			|| (Other.MacroPath.Num() > 0 && HitsWallBox(Other.MacroPath)))
		{
			Other.LocalPath.Reset();
			Other.LocalPathCost = TNumericLimits<int32>::Max();
			Other.MacroPath.Reset();
			Other.LocalRepathCooldown = 0;
		}
	}

	if (DisplacedUnits.Num() > 0)
	{
		FTcnKernelWallDisplacedEvent WallEvent;
		WallEvent.WallHandle = WallHandle;
		WallEvent.DisplacedUnits = MoveTemp(DisplacedUnits);
		PendingWallDisplacedEvents.Add(MoveTemp(WallEvent));
	}
}

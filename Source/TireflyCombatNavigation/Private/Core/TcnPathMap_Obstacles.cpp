// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnPathMap.h"



bool FTcnPathMap::CanAddBlocker(int32 CellIndex) const
{
	return StaticRefCount[CellIndex] - BaseStaticTerrainMask[CellIndex] < MAX_uint16 - 1;
}

void FTcnPathMap::ChangeLandingCoverage(
	TConstArrayView<int32> CellIndices,
	bool bReserve)
{
	if (LandingCellCounts.IsEmpty())
	{
		LandingCellCounts.Init(0, Size);
	}
	for (int32 Index : CellIndices)
	{
		check(InBounds(Index % Width, Index / Width));
		check(bReserve || LandingCellCounts[Index] > 0);
		LandingCellCounts[Index] += bReserve ? 1 : -1;
	}
}

void FTcnPathMap::ChangeBlockerCount(
	int32 CellIndex,
	bool bAdd)
{
	uint16& Count = StaticRefCount[CellIndex];
	check(bAdd ? Count < MAX_uint16 : Count > 0);
	const bool bWasBlocked = Count != 0;
	Count = static_cast<uint16>(bAdd ? Count + 1 : Count - 1);
	if (!bWasBlocked)
	{
		StaticMask[CellIndex] = 1u;
		++StaticBlockedCellCount;
	}
	else if (Count == 0)
	{
		StaticMask[CellIndex] = 0u;
		--StaticBlockedCellCount;
	}
}

bool FTcnPathMap::RasterizeObstacle(
	const FTcnStaticObstacleParams& Params,
	FStaticObstacle& OutObstacle) const
{
	if (Params.Center.ContainsNaN() || Params.Size.ContainsNaN() || !FMath::IsFinite(Params.YawDegrees) ||
		Params.Size.X <= 0.0 || Params.Size.Y <= 0.0)
	{
		return false;
	}

	double SinYaw;
	double CosYaw;
	FMath::SinCos(&SinYaw, &CosYaw, FMath::DegreesToRadians(FRotator::NormalizeAxis(Params.YawDegrees)));
	const double C = FMath::Abs(CosYaw);
	const double S = FMath::Abs(SinYaw);
	const FVector2D Half = Params.Size * 0.5;
	const FVector2D Extent(C * Half.X + S * Half.Y, S * Half.X + C * Half.Y);
	const FVector2D Low = Params.Center - Extent;
	const FVector2D High = Params.Center + Extent;
	if (Low.ContainsNaN() || High.ContainsNaN() || High.X <= 0.0 || High.Y <= 0.0 ||
		Low.X >= PhysicalSize.X || Low.Y >= PhysicalSize.Y)
	{
		return false;
	}

	// 先裁到实际场地，避免界外极大数转格号溢出。末格按物理边界截断后的半宽参与分离轴检测。
	const int32 FirstX = WorldToGridX(FMath::Max(0.0, Low.X));
	const int32 FirstY = WorldToGridY(FMath::Max(0.0, Low.Y));
	const int32 LastX = WorldToGridX(FMath::Min(PhysicalSize.X, High.X));
	const int32 LastY = WorldToGridY(FMath::Min(PhysicalSize.Y, High.Y));
	OutObstacle.Params = Params;
	OutObstacle.Bounds = { FirstX, FirstY, LastX, LastY };
	for (int32 Y = FirstY; Y <= LastY; ++Y)
	{
		const double CenterY = GridToWorldY(Y);
		const double HalfY = CenterY - Y * CellSize;
		const double Dy = CenterY - Params.Center.Y;
		for (int32 X = FirstX; X <= LastX; ++X)
		{
			const double CenterX = GridToWorldX(X);
			const double HalfX = CenterX - X * CellSize;
			const double Dx = CenterX - Params.Center.X;
			// 正面积相交才阻挡，整格矩形不会把共边邻格一并封住。
			if (FMath::Abs(Dx) >= Extent.X + HalfX - UE_DOUBLE_SMALL_NUMBER ||
				FMath::Abs(Dy) >= Extent.Y + HalfY - UE_DOUBLE_SMALL_NUMBER ||
				FMath::Abs(Dx * CosYaw + Dy * SinYaw) >= Half.X + C * HalfX + S * HalfY - UE_DOUBLE_SMALL_NUMBER ||
				FMath::Abs(Dy * CosYaw - Dx * SinYaw) >= Half.Y + S * HalfX + C * HalfY - UE_DOUBLE_SMALL_NUMBER)
			{
				continue;
			}
			const int32 Idx = Y * Width + X;
			if (!CanAddBlocker(Idx))
			{
				return false;
			}
			OutObstacle.CoveredCells.Add(Idx);
		}
	}
	return !OutObstacle.CoveredCells.IsEmpty();
}

void FTcnPathMap::StampObstacle(
	const FStaticObstacle& Obstacle,
	bool bAdd)
{
	for (int32 Idx : Obstacle.CoveredCells)
	{
		uint16& Count = StaticObstacleRefCount[Idx];
		Count = static_cast<uint16>(bAdd ? Count + 1 : Count - 1);
		ChangeBlockerCount(Idx, bAdd);
	}
	const FTcnGridRect& Rect = Obstacle.Bounds;
	StampPyramidRect(Rect.MinX, Rect.MinY, Rect.MaxX, Rect.MaxY);
}

bool FTcnPathMap::HasStaticObstacle(FTcnStaticObstacleHandle Handle) const
{
	return StaticObstacles.IsValidIndex(Handle.Index) &&
		StaticObstacles[Handle.Index].Generation == Handle.Generation &&
		!StaticObstacles[Handle.Index].CoveredCells.IsEmpty();
}

FTcnStaticObstacleHandle FTcnPathMap::AddStaticObstacle(const FTcnStaticObstacleParams& LocalParams)
{
	FStaticObstacle NewObstacle;
	if (!RasterizeObstacle(LocalParams, NewObstacle))
	{
		return {};
	}

	FTcnStaticObstacleHandle Handle;
	Handle.Index = FreeStaticObstacleIndices.IsEmpty()
		? StaticObstacles.AddDefaulted() : FreeStaticObstacleIndices.Pop(EAllowShrinking::No);
	FStaticObstacle& Slot = StaticObstacles[Handle.Index];
	Handle.Generation = Slot.Generation == MAX_uint32 ? 1u : Slot.Generation + 1u;
	NewObstacle.Generation = Handle.Generation;
	Slot = MoveTemp(NewObstacle);
	StampObstacle(Slot, true);
	return Handle;
}

bool FTcnPathMap::ReplaceStaticObstacle(
	FTcnStaticObstacleHandle Handle,
	const FTcnStaticObstacleParams& LocalParams)
{
	FStaticObstacle Replacement;
	if (!HasStaticObstacle(Handle) || !RasterizeObstacle(LocalParams, Replacement))
	{
		return false;
	}

	// 所有可能失败的操作都在撤销旧覆盖之前完成。
	FStaticObstacle& Slot = StaticObstacles[Handle.Index];
	Replacement.Generation = Handle.Generation;
	StampObstacle(Slot, false);
	Slot = MoveTemp(Replacement);
	StampObstacle(Slot, true);
	return true;
}

bool FTcnPathMap::RefreshStaticObstacle(FTcnStaticObstacleHandle Handle)
{
	return HasStaticObstacle(Handle) && ReplaceStaticObstacle(Handle, StaticObstacles[Handle.Index].Params);
}

bool FTcnPathMap::RemoveStaticObstacle(FTcnStaticObstacleHandle Handle)
{
	if (!HasStaticObstacle(Handle))
	{
		return false;
	}
	FStaticObstacle& Obstacle = StaticObstacles[Handle.Index];
	StampObstacle(Obstacle, false);
	Obstacle.CoveredCells.Reset();
	FreeStaticObstacleIndices.Add(Handle.Index);
	return true;
}

bool FTcnPathMap::TryGetObstacleCells(
	FTcnStaticObstacleHandle Handle,
	TArray<FIntPoint>& OutCells) const
{
	OutCells.Reset();
	if (!HasStaticObstacle(Handle))
	{
		return false;
	}
	for (int32 Idx : StaticObstacles[Handle.Index].CoveredCells)
	{
		OutCells.Emplace(Idx % Width, Idx / Width);
	}
	return true;
}

bool FTcnPathMap::ReadCellLayers(
	FIntPoint Cell,
	TConstArrayView<FTcnUnitRecord> Units,
	FTcnCellInfo& OutInfo) const
{
	OutInfo = FTcnCellInfo{};
	if (!InBounds(Cell.X, Cell.Y))
	{
		return false;
	}

	const int32 Idx = Cell.Y * Width + Cell.X;
	OutInfo.Cell = Cell;
	OutInfo.bTerrainBlocked = BaseStaticTerrainMask[Idx] != 0;
	OutInfo.StaticObstacleCount = StaticObstacleRefCount[Idx];
	OutInfo.DynamicWallCount = StaticRefCount[Idx] - BaseStaticTerrainMask[Idx] - OutInfo.StaticObstacleCount;
	OutInfo.bStaticBlocked = OutInfo.StaticObstacleCount > 0;
	OutInfo.bDynamicBlocked = OutInfo.DynamicWallCount > 0;
	OutInfo.bPassable = !IsCellStaticBlocked(Cell.X, Cell.Y);
	OutInfo.bFree = !IsCellDynamicBlocked(Cell.X, Cell.Y);

	// 单格视图不走扫掠去重，不改写 QueryStamp、IgnoreCount 或搜索预算。
	for (int32 Id : Cells[Idx])
	{
		const FTcnFootprint& Footprint = Footprints[Id];
		if (!Footprint.bEnabled || Footprint.IgnoreCount > 0)
		{
			continue;
		}
		if (Footprint.bIsStatic)
		{
			OutInfo.bStaticBlocked = true;
			continue;
		}
		if (Footprint.OwnerUnitIndex >= static_cast<uint32>(Units.Num()))
		{
			continue;
		}
		const FTcnUnitRecord& Unit = Units[Footprint.OwnerUnitIndex];
		if (Unit.bActive && Unit.FootprintId == Id)
		{
			const FTcnUnitHandle Handle{ Footprint.OwnerUnitIndex, Unit.Generation, SimulationId };
			if (Unit.ForcedMotion.bActive && Unit.ForcedMotion.bReserved)
			{
				OutInfo.Reservations.Add(Handle);
			}
			else
			{
				OutInfo.Occupants.Add(Handle);
			}
		}
	}
	return true;
}

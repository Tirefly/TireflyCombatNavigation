// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnPathMap.h"
#include "Core/TcnRuntimeScope.h"

static constexpr uint8 TcnStaticTerrainBlocked = 0x01u;

FTcnPathMap::FTcnPathMap()
{
	Reset(TcnConstants::DefaultGridWidth, TcnConstants::DefaultGridHeight, TcnConstants::DefaultCellSize);
}

bool FTcnPathMap::HasValidCoverage(
	FIntPoint GridSize,
	double InCellSize,
	FVector2D Extent)
{
	if (GridSize.X <= 0 || GridSize.Y <= 0 || GridSize.X > MAX_int32 / GridSize.Y ||
		!FMath::IsFinite(InCellSize) || InCellSize <= 0.0 || Extent.ContainsNaN())
	{
		return false;
	}
	const double FullWidth = GridSize.X * InCellSize;
	const double FullHeight = GridSize.Y * InCellSize;
	if (!FMath::IsFinite(FullWidth) || !FMath::IsFinite(FullHeight))
	{
		return false;
	}
	return Extent.IsZero() ||
		(Extent.X > (GridSize.X - 1) * InCellSize && Extent.Y > (GridSize.Y - 1) * InCellSize &&
			Extent.X <= FullWidth + UE_DOUBLE_SMALL_NUMBER && Extent.Y <= FullHeight + UE_DOUBLE_SMALL_NUMBER);
}

void FTcnPathMap::InitializeFromProvider(
	const ITcnStaticNavProvider& Provider,
	FVector2D InPhysicalSize)
{
	Reset(Provider.GetGridWidth(), Provider.GetGridHeight(), Provider.GetCellSize(), InPhysicalSize);

	TArray<uint8> InitialMask;
	Provider.FillInitialStaticBlockedMask(InitialMask);
	const int32 Count = FMath::Min(InitialMask.Num(), Size);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (InitialMask[Index] != 0u)
		{
			BaseStaticTerrainMask[Index] = 1u;
			StaticRefCount[Index] = 1u;
			StaticMask[Index] = TcnStaticTerrainBlocked;
			++StaticBlockedCellCount;
		}
	}

	RebuildPyramid();
}

void FTcnPathMap::Reset(
	int32 InWidth,
	int32 InHeight,
	double InCellSize,
	FVector2D InPhysicalSize)
{
	// 原生 Reset 无返回值，错误配置置为空场，禁止把界外实体登记到被裁剪的末格。
	const bool bValid = HasValidCoverage(FIntPoint(InWidth, InHeight), InCellSize, InPhysicalSize);
	Width = bValid ? InWidth : 1;
	Height = bValid ? InHeight : 1;
	Size = Width * Height;
	CellSize = bValid ? InCellSize : TcnConstants::DefaultCellSize;
	PhysicalSize = FVector2D::ZeroVector;
	if (bValid)
	{
		PhysicalSize = InPhysicalSize.IsZero() ? FVector2D(Width * CellSize, Height * CellSize) : InPhysicalSize;
	}

	StaticMask.Init(0u, Size);
	BaseStaticTerrainMask.Init(0u, Size);
	StaticRefCount.Init(0u, Size);
	SimulationId = TcnRuntimeScope::Allocate();
	StaticObstacleRefCount.Init(0u, Size);
	LandingCellCounts.Reset();
	StaticObstacles.Reset();
	FreeStaticObstacleIndices.Reset();
	StaticBlockedCellCount = 0;

	Cells.SetNum(Size);
	for (int32 Index = 0; Index < Size; ++Index)
	{
		Cells[Index].Reset();
	}

	Footprints.Reset();
	FreeFootprintIds.Reset();
	QueryStamp = 1u;

	DynamicWalls.Reset();
	FreeWallIndices.Reset();
	ActiveDynamicWallCount = 0;

	PyrWidth[0] = (Width + 1) / 2;
	PyrHeight[0] = (Height + 1) / 2;
	PyrWidth[1] = (Width + 3) / 4;
	PyrHeight[1] = (Height + 3) / 4;
	PyrWidth[2] = (Width + 7) / 8;
	PyrHeight[2] = (Height + 7) / 8;

	for (int32 Level = 0; Level < 3; ++Level)
	{
		Pyramid[Level].Init(0u, PyrWidth[Level] * PyrHeight[Level]);
	}
}

void FTcnPathMap::ResetDynamicState()
{
	// 动态墙仍须按原覆盖引用撤销，不能把重叠的地形与静态矩形一起清掉。
	ClearDynamicWalls();
	DynamicWalls.Reset();
	FreeWallIndices.Reset();
	LandingCellCounts.Reset();
	QueryStamp = 1u;

	// 允许原生调用方单独插入静态占位，只回收非静态池槽。
	bool bHasStatic = false;
	for (int32 Index = 0; Index < Footprints.Num(); ++Index)
	{
		FTcnFootprint& Footprint = Footprints[Index];
		if (Footprint.bEnabled && Footprint.bIsStatic)
		{
			bHasStatic = true;
			Footprint.VisitStamp = 0u;
		}
		else if (Footprint.bEnabled)
		{
			ReleaseFootprint(Index);
		}
	}
	if (!bHasStatic)
	{
		Footprints.Reset();
		FreeFootprintIds.Reset();
	}
	SimulationId = TcnRuntimeScope::Allocate();
}

FTcnGridRect FTcnPathMap::ComputeUnitRect(double WorldX, double WorldY, double CollisionRadius) const
{
	const int32 Tier = TcnConstants::GetCollisionTier(CollisionRadius, CellSize);
	const int32 Gx = WorldToGridX(WorldX);
	const int32 Gy = WorldToGridY(WorldY);

	if (Tier == 0)
	{
		return { Gx, Gy, Gx, Gy };
	}

	if (Tier == 1)
	{
		const double HalfExtent = CollisionRadius * 0.45;
		const int32 MinX = FMath::Max(0, TcnConstants::FloorGridCoordinate((WorldX - HalfExtent) / CellSize));
		const int32 MinY = FMath::Max(0, TcnConstants::FloorGridCoordinate((WorldY - HalfExtent) / CellSize));
		const int32 MaxX = FMath::Min(Width - 1, TcnConstants::FloorGridCoordinate((WorldX + HalfExtent) / CellSize));
		const int32 MaxY = FMath::Min(Height - 1, TcnConstants::FloorGridCoordinate((WorldY + HalfExtent) / CellSize));
		return { MinX, MinY, MaxX, MaxY };
	}

	if (Tier == 2)
	{
		const int32 BaseX = TcnConstants::FloorGridCoordinate(WorldX / CellSize - 0.5);
		const int32 BaseY = TcnConstants::FloorGridCoordinate(WorldY / CellSize - 0.5);
		return {
			FMath::Max(0, BaseX),
			FMath::Max(0, BaseY),
			FMath::Min(Width - 1, BaseX + 1),
			FMath::Min(Height - 1, BaseY + 1)
		};
	}

	return {
		FMath::Max(0, Gx - 1),
		FMath::Max(0, Gy - 1),
		FMath::Min(Width - 1, Gx + 1),
		FMath::Min(Height - 1, Gy + 1)
	};
}

int32 FTcnPathMap::AllocateFootprint(uint32 OwnerUnitIndex, bool bIsStatic)
{
	int32 FootprintId = INDEX_NONE;
	if (FreeFootprintIds.Num() > 0)
	{
		FootprintId = FreeFootprintIds.Pop(EAllowShrinking::No);
		Footprints[FootprintId] = FTcnFootprint{};
	}
	else
	{
		FootprintId = Footprints.AddDefaulted();
	}

	FTcnFootprint& Fp = Footprints[FootprintId];
	Fp.OwnerUnitIndex = OwnerUnitIndex;
	Fp.bIsStatic = bIsStatic;
	Fp.bEnabled = true;
	Fp.IgnoreCount = 0;
	Fp.bInMap = false;
	return FootprintId;
}

void FTcnPathMap::ReleaseFootprint(int32 FootprintId)
{
	if (!Footprints.IsValidIndex(FootprintId))
	{
		return;
	}
	RemoveFootprint(FootprintId);
	FTcnFootprint& Fp = Footprints[FootprintId];
	Fp.bEnabled = false;
	Fp.OwnerUnitIndex = MAX_uint32;
	Fp.IgnoreCount = 0;
	FreeFootprintIds.Add(FootprintId);
}

FTcnFootprint* FTcnPathMap::GetFootprint(int32 FootprintId)
{
	return Footprints.IsValidIndex(FootprintId) ? &Footprints[FootprintId] : nullptr;
}

const FTcnFootprint* FTcnPathMap::GetFootprint(int32 FootprintId) const
{
	return Footprints.IsValidIndex(FootprintId) ? &Footprints[FootprintId] : nullptr;
}

void FTcnPathMap::InsertFootprint(int32 FootprintId, int32 MinX, int32 MinY, int32 MaxX, int32 MaxY)
{
	if (!Footprints.IsValidIndex(FootprintId))
	{
		return;
	}

	if (Footprints[FootprintId].bInMap)
	{
		RemoveFootprint(FootprintId);
	}

	FTcnFootprint& Fp = Footprints[FootprintId];
	Fp.MinX = FMath::Max(0, MinX);
	Fp.MinY = FMath::Max(0, MinY);
	Fp.MaxX = FMath::Min(Width - 1, MaxX);
	Fp.MaxY = FMath::Min(Height - 1, MaxY);

	for (int32 Y = Fp.MinY; Y <= Fp.MaxY; ++Y)
	{
		const int32 Row = Y * Width;
		for (int32 X = Fp.MinX; X <= Fp.MaxX; ++X)
		{
			Cells[Row + X].Add(FootprintId);
		}
	}

	Fp.bInMap = true;
	if (Fp.bIsStatic)
	{
		StampPyramidRect(Fp.MinX, Fp.MinY, Fp.MaxX, Fp.MaxY);
	}
}

void FTcnPathMap::RemoveFootprint(int32 FootprintId)
{
	if (!Footprints.IsValidIndex(FootprintId))
	{
		return;
	}

	FTcnFootprint& Fp = Footprints[FootprintId];
	if (!Fp.bInMap)
	{
		return;
	}

	for (int32 Y = Fp.MinY; Y <= Fp.MaxY; ++Y)
	{
		const int32 Row = Y * Width;
		for (int32 X = Fp.MinX; X <= Fp.MaxX; ++X)
		{
			TArray<int32>& CellList = Cells[Row + X];
			const int32 FoundIdx = CellList.IndexOfByKey(FootprintId);
			if (FoundIdx != INDEX_NONE)
			{
				CellList.RemoveAt(FoundIdx, 1, EAllowShrinking::No);
			}
		}
	}

	Fp.bInMap = false;
	if (Fp.bIsStatic)
	{
		StampPyramidRect(Fp.MinX, Fp.MinY, Fp.MaxX, Fp.MaxY);
	}
}

void FTcnPathMap::ReserveUnitFootprintAt(int32 FootprintId, double WorldX, double WorldY, double CollisionRadius)
{
	if (!Footprints.IsValidIndex(FootprintId))
	{
		return;
	}

	const FTcnGridRect Rect = ComputeUnitRect(WorldX, WorldY, CollisionRadius);
	const FTcnFootprint& Fp = Footprints[FootprintId];
	if (Fp.bInMap
		&& Fp.MinX == Rect.MinX
		&& Fp.MinY == Rect.MinY
		&& Fp.MaxX == Rect.MaxX
		&& Fp.MaxY == Rect.MaxY)
	{
		return;
	}

	InsertFootprint(FootprintId, Rect.MinX, Rect.MinY, Rect.MaxX, Rect.MaxY);
}

void FTcnPathMap::IncrementIgnoreCount(int32 FootprintId)
{
	if (Footprints.IsValidIndex(FootprintId))
	{
		++Footprints[FootprintId].IgnoreCount;
	}
}

void FTcnPathMap::DecrementIgnoreCount(int32 FootprintId)
{
	if (Footprints.IsValidIndex(FootprintId))
	{
		--Footprints[FootprintId].IgnoreCount;
	}
}

void FTcnPathMap::AddStaticObstacleRect(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY)
{
	if (MaxX < 0 || MaxY < 0 || MinX >= Width || MinY >= Height)
	{
		return;
	}
	const int32 ClampedMinX = FMath::Clamp(MinX, 0, Width - 1);
	const int32 ClampedMinY = FMath::Clamp(MinY, 0, Height - 1);
	const int32 ClampedMaxX = FMath::Clamp(MaxX, 0, Width - 1);
	const int32 ClampedMaxY = FMath::Clamp(MaxY, 0, Height - 1);
	if (ClampedMaxX < ClampedMinX || ClampedMaxY < ClampedMinY)
	{
		return;
	}

	for (int32 Y = ClampedMinY; Y <= ClampedMaxY; ++Y)
	{
		const int32 Row = Y * Width;
		for (int32 X = ClampedMinX; X <= ClampedMaxX; ++X)
		{
			const int32 Idx = Row + X;
			if (!CanAddBlocker(Idx))
			{
				return;
			}
		}
	}

	for (int32 Y = ClampedMinY; Y <= ClampedMaxY; ++Y)
	{
		for (int32 X = ClampedMinX; X <= ClampedMaxX; ++X)
		{
			const int32 Idx = Y * Width + X;
			++StaticObstacleRefCount[Idx];
			ChangeBlockerCount(Idx, true);
		}
	}

	StampPyramidRect(ClampedMinX, ClampedMinY, ClampedMaxX, ClampedMaxY);
}

void FTcnPathMap::SyncStaticTerrainRect(
	const ITcnStaticNavProvider& Provider,
	int32 MinX,
	int32 MinY,
	int32 MaxX,
	int32 MaxY)
{
	const int32 ClampedMinX = FMath::Clamp(MinX, 0, Width - 1);
	const int32 ClampedMinY = FMath::Clamp(MinY, 0, Height - 1);
	const int32 ClampedMaxX = FMath::Clamp(MaxX, 0, Width - 1);
	const int32 ClampedMaxY = FMath::Clamp(MaxY, 0, Height - 1);
	if (ClampedMaxX < ClampedMinX || ClampedMaxY < ClampedMinY)
	{
		return;
	}

	for (int32 Y = ClampedMinY; Y <= ClampedMaxY; ++Y)
	{
		const int32 Row = Y * Width;
		for (int32 X = ClampedMinX; X <= ClampedMaxX; ++X)
		{
			const int32 Idx = Row + X;
			const uint8 NewBlocked = Provider.IsStaticBlockedCell(X, Y) ? 1u : 0u;
			const uint8 OldBlocked = BaseStaticTerrainMask[Idx];
			if (NewBlocked == OldBlocked)
			{
				continue;
			}

			BaseStaticTerrainMask[Idx] = NewBlocked;
			ChangeBlockerCount(Idx, NewBlocked != 0u);
		}
	}

	StampPyramidRect(ClampedMinX, ClampedMinY, ClampedMaxX, ClampedMaxY);
}

FTcnDynamicWallHandle FTcnPathMap::AddDynamicWall(const FTcnDynamicWallParams& Params)
{
	double Nx = Params.NormalX;
	double Ny = Params.NormalY;
	const double NLen = FMath::Sqrt(Nx * Nx + Ny * Ny);
	if (NLen > 1e-6)
	{
		Nx /= NLen;
		Ny /= NLen;
	}
	else
	{
		Nx = 1.0;
		Ny = 0.0;
	}

	const double Tx = -Ny;
	const double Ty = Nx;
	const double HalfL = FMath::Max(0.0, Params.HalfLength);
	const double HalfT = FMath::Max(0.0, Params.HalfThickness);

	const double ExtX = FMath::Abs(Nx) * HalfT + FMath::Abs(Tx) * HalfL + CellSize * 0.5;
	const double ExtY = FMath::Abs(Ny) * HalfT + FMath::Abs(Ty) * HalfL + CellSize * 0.5;
	const int32 MinX = WorldToGridX(Params.CenterX - ExtX);
	const int32 MaxX = WorldToGridX(Params.CenterX + ExtX);
	const int32 MinY = WorldToGridY(Params.CenterY - ExtY);
	const int32 MaxY = WorldToGridY(Params.CenterY + ExtY);

	// 与 JS 实测对齐的保守边距：0.25 格沿切线、0.32 格沿法线
	const double PadL = HalfL + CellSize * TcnConstants::WallObbPadLengthCells;
	const double PadT = HalfT + CellSize * TcnConstants::WallObbPadThicknessCells;

	TArray<int32> CoveredCells;
	int32 ActualMinX = Width - 1;
	int32 ActualMinY = Height - 1;
	int32 ActualMaxX = 0;
	int32 ActualMaxY = 0;

	for (int32 Gy = MinY; Gy <= MaxY; ++Gy)
	{
		const double Wy = GridToWorldY(Gy);
		for (int32 Gx = MinX; Gx <= MaxX; ++Gx)
		{
			const double Wx = GridToWorldX(Gx);
			const double Dx = Wx - Params.CenterX;
			const double Dy = Wy - Params.CenterY;
			const double ProjN = Dx * Nx + Dy * Ny;
			const double ProjT = Dx * Tx + Dy * Ty;
			if (FMath::Abs(ProjN) <= PadT && FMath::Abs(ProjT) <= PadL)
			{
				const int32 Idx = Gy * Width + Gx;
				if (!CanAddBlocker(Idx))
				{
					return FTcnDynamicWallHandle::Invalid();
				}
				CoveredCells.Add(Idx);
				ActualMinX = FMath::Min(ActualMinX, Gx);
				ActualMaxX = FMath::Max(ActualMaxX, Gx);
				ActualMinY = FMath::Min(ActualMinY, Gy);
				ActualMaxY = FMath::Max(ActualMaxY, Gy);
			}
		}
	}

	if (CoveredCells.Num() == 0)
	{
		return FTcnDynamicWallHandle::Invalid();
	}
	for (int32 CellIndex : CoveredCells)
	{
		ChangeBlockerCount(CellIndex, true);
	}

	uint32 SlotIndex = 0u;
	if (FreeWallIndices.Num() > 0)
	{
		SlotIndex = FreeWallIndices.Pop(EAllowShrinking::No);
	}
	else
	{
		SlotIndex = static_cast<uint32>(DynamicWalls.AddDefaulted());
	}

	FTcnDynamicWallRecord& Wall = DynamicWalls[SlotIndex];
	Wall.Generation = (Wall.Generation == 0u) ? 1u : (Wall.Generation + 1u);
	if (Wall.Generation == 0u)
	{
		Wall.Generation = 1u;
	}
	Wall.bActive = true;
	Wall.CenterX = Params.CenterX;
	Wall.CenterY = Params.CenterY;
	Wall.Length = HalfL * 2.0;
	Wall.Thickness = HalfT * 2.0;
	Wall.NormalAngle = FMath::Atan2(Ny, Nx);
	Wall.NormalX = Nx;
	Wall.NormalY = Ny;
	Wall.TangentX = Tx;
	Wall.TangentY = Ty;
	Wall.MinX = ActualMinX;
	Wall.MinY = ActualMinY;
	Wall.MaxX = ActualMaxX;
	Wall.MaxY = ActualMaxY;
	Wall.Duration = Params.Duration;
	Wall.Remaining = Params.Duration;
	Wall.CooperationGroupId = (Params.CooperationGroupId > 0) ? static_cast<uint32>(Params.CooperationGroupId) : 0u;
	Wall.CoveredCells = MoveTemp(CoveredCells);

	++ActiveDynamicWallCount;
	StampPyramidRect(Wall.MinX, Wall.MinY, Wall.MaxX, Wall.MaxY);

	return FTcnDynamicWallHandle{ SlotIndex, Wall.Generation, SimulationId };
}

bool FTcnPathMap::RemoveDynamicWall(FTcnDynamicWallHandle Handle)
{
	if (!Handle.IsValid() || Handle.Scope != SimulationId || !DynamicWalls.IsValidIndex(static_cast<int32>(Handle.Index)))
	{
		return false;
	}

	FTcnDynamicWallRecord& Wall = DynamicWalls[Handle.Index];
	if (!Wall.bActive || Wall.Generation != Handle.Generation)
	{
		return false;
	}

	for (int32 CellIdx : Wall.CoveredCells)
	{
		ChangeBlockerCount(CellIdx, false);
	}

	const int32 MinX = Wall.MinX;
	const int32 MinY = Wall.MinY;
	const int32 MaxX = Wall.MaxX;
	const int32 MaxY = Wall.MaxY;

	Wall.bActive = false;
	Wall.CoveredCells.Reset();
	if (Wall.Generation != MAX_uint32)
	{
		FreeWallIndices.Add(Handle.Index);
	}
	--ActiveDynamicWallCount;

	StampPyramidRect(MinX, MinY, MaxX, MaxY);
	return true;
}

void FTcnPathMap::ClearDynamicWalls()
{
	for (int32 Index = 0; Index < DynamicWalls.Num(); ++Index)
	{
		if (DynamicWalls[Index].bActive)
		{
			RemoveDynamicWall(FTcnDynamicWallHandle{ static_cast<uint32>(Index), DynamicWalls[Index].Generation, SimulationId });
		}
	}
}

const FTcnDynamicWallRecord* FTcnPathMap::GetDynamicWall(FTcnDynamicWallHandle Handle) const
{
	if (!Handle.IsValid() || Handle.Scope != SimulationId || !DynamicWalls.IsValidIndex(static_cast<int32>(Handle.Index)))
	{
		return nullptr;
	}
	const FTcnDynamicWallRecord& Wall = DynamicWalls[Handle.Index];
	return (Wall.bActive && Wall.Generation == Handle.Generation) ? &Wall : nullptr;
}

FTcnDynamicWallRecord* FTcnPathMap::GetDynamicWallMutable(FTcnDynamicWallHandle Handle)
{
	if (!Handle.IsValid() || Handle.Scope != SimulationId || !DynamicWalls.IsValidIndex(static_cast<int32>(Handle.Index)))
	{
		return nullptr;
	}
	FTcnDynamicWallRecord& Wall = DynamicWalls[Handle.Index];
	return (Wall.bActive && Wall.Generation == Handle.Generation) ? &Wall : nullptr;
}

bool FTcnPathMap::IsCellStaticBlocked(int32 GridX, int32 GridY) const
{
	if (!InBounds(GridX, GridY))
	{
		return true;
	}

	const int32 Idx = GridY * Width + GridX;
	if (StaticMask[Idx] != 0u)
	{
		return true;
	}

	const TArray<int32>& CellList = Cells[Idx];
	for (int32 FootprintId : CellList)
	{
		const FTcnFootprint& Fp = Footprints[FootprintId];
		if (Fp.bEnabled && Fp.bIsStatic && Fp.IgnoreCount <= 0)
		{
			return true;
		}
	}
	return false;
}

bool FTcnPathMap::IsCellDynamicBlocked(int32 GridX, int32 GridY) const
{
	if (!InBounds(GridX, GridY))
	{
		return true;
	}

	const int32 Idx = GridY * Width + GridX;
	if (StaticMask[Idx] != 0u || (!LandingCellCounts.IsEmpty() && LandingCellCounts[Idx] > 0))
	{
		return true;
	}

	const TArray<int32>& CellList = Cells[Idx];
	for (int32 FootprintId : CellList)
	{
		const FTcnFootprint& Fp = Footprints[FootprintId];
		if (Fp.bEnabled && Fp.IgnoreCount <= 0)
		{
			return true;
		}
	}
	return false;
}

bool FTcnPathMap::IsCenterPassableDynamic(int32 GridX, int32 GridY, int32 Tier) const
{
	if (Tier <= 1)
	{
		return !IsCellDynamicBlocked(GridX, GridY);
	}

	if (Tier == 2)
	{
		return !IsCellDynamicBlocked(GridX, GridY)
			&& !IsCellDynamicBlocked(GridX + 1, GridY)
			&& !IsCellDynamicBlocked(GridX, GridY + 1)
			&& !IsCellDynamicBlocked(GridX + 1, GridY + 1);
	}

	for (int32 Dy = -1; Dy <= 1; ++Dy)
	{
		for (int32 Dx = -1; Dx <= 1; ++Dx)
		{
			if (IsCellDynamicBlocked(GridX + Dx, GridY + Dy))
			{
				return false;
			}
		}
	}
	return true;
}

void FTcnPathMap::SweepCollectBlockers(
	double WorldX,
	double WorldY,
	double CollisionRadius,
	uint32 SelfUnitIndex,
	uint32 TargetUnitIndex,
	TArray<uint32>& OutBlockerUnitIndices,
	bool& bOutStaticBlocked)
{
	OutBlockerUnitIndices.Reset();
	bOutStaticBlocked = false;

	const FTcnGridRect Rect = ComputeUnitRect(WorldX, WorldY, CollisionRadius);
	++QueryStamp;
	if (QueryStamp == 0u)
	{
		QueryStamp = 1u;
		for (FTcnFootprint& Fp : Footprints)
		{
			Fp.VisitStamp = 0u;
		}
	}
	const uint32 Stamp = QueryStamp;

	for (int32 Y = Rect.MinY; Y <= Rect.MaxY; ++Y)
	{
		const int32 Row = Y * Width;
		for (int32 X = Rect.MinX; X <= Rect.MaxX; ++X)
		{
			if (!InBounds(X, Y))
			{
				bOutStaticBlocked = true;
				continue;
			}

			const int32 Idx = Row + X;
			if (StaticMask[Idx] != 0u || (!LandingCellCounts.IsEmpty() && LandingCellCounts[Idx] > 0))
			{
				bOutStaticBlocked = true;
			}

			const TArray<int32>& CellList = Cells[Idx];
			for (int32 FootprintId : CellList)
			{
				FTcnFootprint& Fp = Footprints[FootprintId];
				if (!Fp.bEnabled || Fp.IgnoreCount > 0)
				{
					continue;
				}
				if (Fp.bIsStatic)
				{
					bOutStaticBlocked = true;
					continue;
				}
				if (Fp.OwnerUnitIndex == SelfUnitIndex || Fp.OwnerUnitIndex == TargetUnitIndex)
				{
					continue;
				}
				if (Fp.VisitStamp == Stamp)
				{
					continue;
				}
				Fp.VisitStamp = Stamp;
				OutBlockerUnitIndices.Add(Fp.OwnerUnitIndex);
			}
		}
	}
}

bool FTcnPathMap::IsNearTarget(double UnitX, double UnitY, double UnitCollisionRadius, int32 TargetFootprintId) const
{
	if (!Footprints.IsValidIndex(TargetFootprintId) || !Footprints[TargetFootprintId].bInMap)
	{
		return false;
	}

	const int32 Tier = TcnConstants::GetCollisionTier(UnitCollisionRadius, CellSize);
	const TcnConstants::FTcnTierFootprintSpec& Spec = TcnConstants::TierFootprints[Tier];
	const int32 Gx = WorldToGridX(UnitX);
	const int32 Gy = WorldToGridY(UnitY);
	const int32 StartX = Gx - Spec.NearOffset;
	const int32 StartY = Gy - Spec.NearOffset;
	const int32 EndX = StartX + Spec.NearSpan - 1;
	const int32 EndY = StartY + Spec.NearSpan - 1;

	for (int32 Y = StartY; Y <= EndY; ++Y)
	{
		for (int32 X = StartX; X <= EndX; ++X)
		{
			if (!InBounds(X, Y))
			{
				continue;
			}
			const TArray<int32>& CellList = Cells[Y * Width + X];
			if (CellList.Contains(TargetFootprintId))
			{
				return true;
			}
		}
	}
	return false;
}

int32 FTcnPathMap::CountActiveUnitFootprintsInMap() const
{
	int32 Count = 0;
	for (const FTcnFootprint& Fp : Footprints)
	{
		if (Fp.bInMap && !Fp.bIsStatic)
		{
			++Count;
		}
	}
	return Count;
}

void FTcnPathMap::RebuildPyramid()
{
	StampPyramidRect(0, 0, Width - 1, Height - 1);
}

void FTcnPathMap::StampPyramidRect(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY)
{
	TArray<uint8>& L0 = Pyramid[0];
	const int32 W0 = PyrWidth[0];
	const int32 H0 = PyrHeight[0];
	const int32 X0 = FMath::Max(0, MinX / 2);
	const int32 Y0 = FMath::Max(0, MinY / 2);
	const int32 X1 = FMath::Min(W0 - 1, MaxX / 2);
	const int32 Y1 = FMath::Min(H0 - 1, MaxY / 2);

	for (int32 Py = Y0; Py <= Y1; ++Py)
	{
		for (int32 Px = X0; Px <= X1; ++Px)
		{
			int32 Blocked = 0;
			for (int32 Dy = 0; Dy < 2; ++Dy)
			{
				for (int32 Dx = 0; Dx < 2; ++Dx)
				{
					if (IsCellStaticBlocked(Px * 2 + Dx, Py * 2 + Dy))
					{
						++Blocked;
					}
				}
			}
			L0[Py * W0 + Px] = (Blocked == 0) ? 0u : ((Blocked == 4) ? 2u : 1u);
		}
	}

	int32 Cx0 = X0;
	int32 Cy0 = Y0;
	int32 Cx1 = X1;
	int32 Cy1 = Y1;
	for (int32 Level = 1; Level < 3; ++Level)
	{
		const TArray<uint8>& Prev = Pyramid[Level - 1];
		const int32 Pw = PyrWidth[Level - 1];
		const int32 Ph = PyrHeight[Level - 1];
		TArray<uint8>& Curr = Pyramid[Level];
		const int32 Cw = PyrWidth[Level];
		const int32 Ch = PyrHeight[Level];

		Cx0 = FMath::Max(0, Cx0 / 2);
		Cy0 = FMath::Max(0, Cy0 / 2);
		Cx1 = FMath::Min(Cw - 1, Cx1 / 2);
		Cy1 = FMath::Min(Ch - 1, Cy1 / 2);

		for (int32 Py = Cy0; Py <= Cy1; ++Py)
		{
			for (int32 Px = Cx0; Px <= Cx1; ++Px)
			{
				bool bAllFree = true;
				bool bAllBlocked = true;
				for (int32 Dy = 0; Dy < 2; ++Dy)
				{
					for (int32 Dx = 0; Dx < 2; ++Dx)
					{
						const int32 Sx = Px * 2 + Dx;
						const int32 Sy = Py * 2 + Dy;
						const uint8 Val = (Sx < Pw && Sy < Ph) ? Prev[Sy * Pw + Sx] : 2u;
						if (Val != 0u)
						{
							bAllFree = false;
						}
						if (Val != 2u)
						{
							bAllBlocked = false;
						}
					}
				}
				Curr[Py * Cw + Px] = bAllFree ? 0u : (bAllBlocked ? 2u : 1u);
			}
		}
	}
}

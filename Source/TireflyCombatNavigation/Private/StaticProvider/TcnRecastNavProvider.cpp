// Copyright Tirefly. All Rights Reserved.

#include "StaticProvider/TcnRecastNavProvider.h"
#include "Engine/World.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "TcnLogChannel.h"

FTcnRecastNavProvider::FTcnRecastNavProvider()
{
	FillFlatFallback();
}

void FTcnRecastNavProvider::Initialize(
	UWorld* InWorld,
	int32 InGridWidth,
	int32 InGridHeight,
	double InCellSize,
	const FVector& InBoardOrigin,
	const FVector& InQueryExtent)
{
	CachedWorld = InWorld;
	GridWidth = FMath::Max(1, InGridWidth);
	GridHeight = FMath::Max(1, InGridHeight);
	CellSize = (InCellSize > 0.0) ? InCellSize : TcnConstants::DefaultCellSize;
	BoardOrigin = InBoardOrigin;
	QueryExtent = FVector(
		FMath::Max(1.0, InQueryExtent.X),
		FMath::Max(1.0, InQueryExtent.Y),
		FMath::Max(10.0, InQueryExtent.Z));
	bHasValidNavMesh = false;

	const int32 TotalCells = GridWidth * GridHeight;
	StaticBlockedMask.Init(0u, TotalCells);
	SurfaceHeightZ.Init(BoardOrigin.Z, TotalCells);

	if (!InWorld)
	{
		UE_LOG(LogTcn, Warning, TEXT("[FTcnRecastNavProvider] UWorld is null. Falling back to flat passable grid at Z=%.2f."), BoardOrigin.Z);
		FillFlatFallback();
		return;
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(InWorld);
	ANavigationData* DefaultNavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
	if (!NavSys || !DefaultNavData)
	{
		UE_LOG(LogTcn, Warning, TEXT("[FTcnRecastNavProvider] No active NavigationSystem or baked NavMesh in world '%s'. Falling back to flat passable grid at Z=%.2f."),
			*InWorld->GetName(), BoardOrigin.Z);
		FillFlatFallback();
		return;
	}

	int32 ProjectedCount = 0;
	for (int32 CellY = 0; CellY < GridHeight; ++CellY)
	{
		for (int32 CellX = 0; CellX < GridWidth; ++CellX)
		{
			if (SampleSingleCell(NavSys, CellX, CellY))
			{
				++ProjectedCount;
			}
		}
	}

	if (ProjectedCount == 0)
	{
		UE_LOG(LogTcn, Warning, TEXT("[FTcnRecastNavProvider] ProjectPointToNavigation matched 0/%d cells in world '%s' (NavMesh likely unbuilt or outside bounds). Falling back to flat passable grid at Z=%.2f."),
			TotalCells, *InWorld->GetName(), BoardOrigin.Z);
		FillFlatFallback();
		return;
	}

	bHasValidNavMesh = true;
	UE_LOG(LogTcn, Log, TEXT("[FTcnRecastNavProvider] Cached %dx%d grid (passable=%d, blocked=%d) from NavMesh in world '%s'."),
		GridWidth, GridHeight, ProjectedCount, TotalCells - ProjectedCount, *InWorld->GetName());
}

double FTcnRecastNavProvider::GetCellSize() const
{
	return CellSize;
}

int32 FTcnRecastNavProvider::GetGridWidth() const
{
	return GridWidth;
}

int32 FTcnRecastNavProvider::GetGridHeight() const
{
	return GridHeight;
}

double FTcnRecastNavProvider::GetBoardOriginZ() const
{
	return BoardOrigin.Z;
}

bool FTcnRecastNavProvider::IsStaticBlockedCell(int32 CellX, int32 CellY) const
{
	if (CellX < 0 || CellY < 0 || CellX >= GridWidth || CellY >= GridHeight)
	{
		return true;
	}
	return StaticBlockedMask[CellY * GridWidth + CellX] != 0u;
}

void FTcnRecastNavProvider::FillInitialStaticBlockedMask(TArray<uint8>& OutBlockedMask) const
{
	OutBlockedMask = StaticBlockedMask;
}

double FTcnRecastNavProvider::SampleSurfaceHeightZ(double LocalX, double LocalY) const
{
	if (SurfaceHeightZ.Num() == 0 || GridWidth <= 0 || GridHeight <= 0)
	{
		return BoardOrigin.Z;
	}
	const int32 CellX = FMath::Clamp(FMath::FloorToInt(LocalX / CellSize), 0, GridWidth - 1);
	const int32 CellY = FMath::Clamp(FMath::FloorToInt(LocalY / CellSize), 0, GridHeight - 1);
	return SurfaceHeightZ[CellY * GridWidth + CellX];
}

bool FTcnRecastNavProvider::RefreshBounds(
	const FBox& WorldBounds,
	int32& OutMinX,
	int32& OutMinY,
	int32& OutMaxX,
	int32& OutMaxY)
{
	if (!WorldBounds.IsValid)
	{
		return false;
	}

	UWorld* World = CachedWorld.Get();
	UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	ANavigationData* DefaultNavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
	if (!NavSys || !DefaultNavData)
	{
		return false;
	}

	const double LocalMinX = WorldBounds.Min.X - BoardOrigin.X;
	const double LocalMinY = WorldBounds.Min.Y - BoardOrigin.Y;
	const double LocalMaxX = WorldBounds.Max.X - BoardOrigin.X;
	const double LocalMaxY = WorldBounds.Max.Y - BoardOrigin.Y;

	const int32 RawMinX = FMath::FloorToInt(LocalMinX / CellSize);
	const int32 RawMinY = FMath::FloorToInt(LocalMinY / CellSize);
	const int32 RawMaxX = FMath::FloorToInt(LocalMaxX / CellSize);
	const int32 RawMaxY = FMath::FloorToInt(LocalMaxY / CellSize);

	if (RawMaxX < 0 || RawMaxY < 0 || RawMinX >= GridWidth || RawMinY >= GridHeight)
	{
		return false;
	}

	OutMinX = FMath::Clamp(RawMinX, 0, GridWidth - 1);
	OutMinY = FMath::Clamp(RawMinY, 0, GridHeight - 1);
	OutMaxX = FMath::Clamp(RawMaxX, 0, GridWidth - 1);
	OutMaxY = FMath::Clamp(RawMaxY, 0, GridHeight - 1);

	int32 ProjectedInRect = 0;
	for (int32 CellY = OutMinY; CellY <= OutMaxY; ++CellY)
	{
		for (int32 CellX = OutMinX; CellX <= OutMaxX; ++CellX)
		{
			if (SampleSingleCell(NavSys, CellX, CellY))
			{
				++ProjectedInRect;
			}
		}
	}

	if (ProjectedInRect > 0)
	{
		bHasValidNavMesh = true;
	}
	return true;
}

void FTcnRecastNavProvider::FillFlatFallback()
{
	const int32 TotalCells = GridWidth * GridHeight;
	StaticBlockedMask.Init(0u, TotalCells);
	SurfaceHeightZ.Init(BoardOrigin.Z, TotalCells);
	bHasValidNavMesh = false;
}

bool FTcnRecastNavProvider::SampleSingleCell(UNavigationSystemV1* NavSys, int32 CellX, int32 CellY)
{
	const int32 Idx = CellY * GridWidth + CellX;
	const double WorldX = BoardOrigin.X + (static_cast<double>(CellX) + 0.5) * CellSize;
	const double WorldY = BoardOrigin.Y + (static_cast<double>(CellY) + 0.5) * CellSize;
	const FVector QueryPoint(WorldX, WorldY, BoardOrigin.Z);

	FNavLocation ProjectedLoc;
	if (NavSys && NavSys->ProjectPointToNavigation(QueryPoint, ProjectedLoc, QueryExtent))
	{
		StaticBlockedMask[Idx] = 0u;
		SurfaceHeightZ[Idx] = ProjectedLoc.Location.Z;
		return true;
	}

	StaticBlockedMask[Idx] = 1u;
	SurfaceHeightZ[Idx] = BoardOrigin.Z;
	return false;
}

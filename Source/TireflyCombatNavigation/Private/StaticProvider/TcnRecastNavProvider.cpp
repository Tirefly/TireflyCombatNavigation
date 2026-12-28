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
	const FVector& InQueryExtent,
	double InBoardYawDegrees,
	FVector2D InPhysicalSize)
{
	CachedWorld = InWorld;
	GridWidth = FMath::Max(1, InGridWidth);
	GridHeight = FMath::Max(1, InGridHeight);
	CellSize = (InCellSize > 0.0) ? InCellSize : TcnConstants::DefaultCellSize;
	Board = FTcnBoardTransform(InBoardOrigin, InBoardYawDegrees);
	PhysicalSize = InPhysicalSize.IsZero() ? FVector2D(GridWidth * CellSize, GridHeight * CellSize) : InPhysicalSize;
	QueryExtent = FVector(
		FMath::Max(1.0, InQueryExtent.X),
		FMath::Max(1.0, InQueryExtent.Y),
		FMath::Max(10.0, InQueryExtent.Z));
	bHasValidNavMesh = false;

	const int32 TotalCells = GridWidth * GridHeight;
	StaticBlockedMask.Init(0u, TotalCells);
	SurfaceHeightZ.Init(Board.Origin.Z, TotalCells);

	if (!InWorld)
	{
		UE_LOG(LogTcn, Warning, TEXT("[FTcnRecastNavProvider] UWorld is null. Falling back to flat passable grid at Z=%.2f."), Board.Origin.Z);
		FillFlatFallback();
		return;
	}

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(InWorld);
	ANavigationData* DefaultNavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
	if (!NavSys || !DefaultNavData)
	{
		UE_LOG(LogTcn, Warning, TEXT("[FTcnRecastNavProvider] No active NavigationSystem or baked NavMesh in world '%s'. Falling back to flat passable grid at Z=%.2f."),
			*InWorld->GetName(), Board.Origin.Z);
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
			TotalCells, *InWorld->GetName(), Board.Origin.Z);
		FillFlatFallback();
		return;
	}

	bHasValidNavMesh = true;
	ProjectedCellCount = ProjectedCount;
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
	return Board.Origin.Z;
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
		return Board.Origin.Z;
	}
	const int32 CellX = FMath::Clamp(TcnConstants::FloorGridCoordinate(LocalX / CellSize), 0, GridWidth - 1);
	const int32 CellY = FMath::Clamp(TcnConstants::FloorGridCoordinate(LocalY / CellSize), 0, GridHeight - 1);
	return SurfaceHeightZ[CellY * GridWidth + CellX];
}

bool FTcnRecastNavProvider::RefreshBounds(
	const FBox& WorldBounds,
	int32& OutMinX,
	int32& OutMinY,
	int32& OutMaxX,
	int32& OutMaxY)
{
	if (!WorldBounds.IsValid || WorldBounds.Min.ContainsNaN() || WorldBounds.Max.ContainsNaN())
	{
		return false;
	}

	UWorld* World = CachedWorld.Get();
	UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	ANavigationData* DefaultNavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
	// 旋转后的世界包围盒不能只转换一对对角点。
	FBox2D LocalBounds(ForceInit);
	LocalBounds += Board.ToLocalXY(FVector2D(WorldBounds.Min));
	LocalBounds += Board.ToLocalXY(FVector2D(WorldBounds.Max));
	LocalBounds += Board.ToLocalXY(FVector2D(WorldBounds.Min.X, WorldBounds.Max.Y));
	LocalBounds += Board.ToLocalXY(FVector2D(WorldBounds.Max.X, WorldBounds.Min.Y));

	if (LocalBounds.Max.X < 0.0 || LocalBounds.Max.Y < 0.0 ||
		LocalBounds.Min.X >= PhysicalSize.X || LocalBounds.Min.Y >= PhysicalSize.Y)
	{
		return false;
	}

	// 回退时格子里没有上次投影的阻挡信息。恢复时要整图获取一次，不能把剩余平地混入有效地形。
	auto MarkWholeMap = [this, &OutMinX, &OutMinY, &OutMaxX, &OutMaxY]()
	{
		OutMinX = 0;
		OutMinY = 0;
		OutMaxX = GridWidth - 1;
		OutMaxY = GridHeight - 1;
	};
	if (!DefaultNavData)
	{
		if (!bHasValidNavMesh)
		{
			return false;
		}
		FillFlatFallback();
		MarkWholeMap();
		UE_LOG(LogTcn, Warning, TEXT("[FTcnRecastNavProvider] Navigation data lost on refresh. Using plane fallback."));
		return true;
	}
	if (!bHasValidNavMesh)
	{
		const FVector Origin = Board.Origin;
		const FVector Extent = QueryExtent;
		Initialize(World, GridWidth, GridHeight, CellSize, Origin, Extent,
			FMath::RadiansToDegrees(Board.YawRadians), PhysicalSize);
		MarkWholeMap();
		return bHasValidNavMesh;
	}

	// 局部两轴筛掉分离的行列，再沿世界两轴逐格检查，排除旋转包围盒四角的无关格。
	const int32 FirstX = TcnConstants::FloorGridCoordinate(FMath::Max(0.0, LocalBounds.Min.X) / CellSize);
	const int32 FirstY = TcnConstants::FloorGridCoordinate(FMath::Max(0.0, LocalBounds.Min.Y) / CellSize);
	const int32 LastX = FMath::Min(GridWidth - 1, TcnConstants::FloorGridCoordinate(FMath::Min(PhysicalSize.X, LocalBounds.Max.X) / CellSize));
	const int32 LastY = FMath::Min(GridHeight - 1, TcnConstants::FloorGridCoordinate(FMath::Min(PhysicalSize.Y, LocalBounds.Max.Y) / CellSize));
	const FVector2D AxisX = Board.ToWorldVector(FVector2D(1.0, 0.0)).GetAbs();
	const FVector2D AxisY = Board.ToWorldVector(FVector2D(0.0, 1.0)).GetAbs();
	OutMinX = GridWidth;
	OutMinY = GridHeight;
	OutMaxX = -1;
	OutMaxY = -1;

	for (int32 CellY = FirstY; CellY <= LastY; ++CellY)
	{
		const double Y = TcnConstants::GridCenter(CellY, CellSize, PhysicalSize.Y);
		for (int32 CellX = FirstX; CellX <= LastX; ++CellX)
		{
			const double X = TcnConstants::GridCenter(CellX, CellSize, PhysicalSize.X);
			const FVector2D Center = Board.ToWorldXY(FVector2D(X, Y));
			const FVector2D HalfSize = AxisX * (X - CellX * CellSize) + AxisY * (Y - CellY * CellSize);
			if (Center.X + HalfSize.X < WorldBounds.Min.X || Center.X - HalfSize.X > WorldBounds.Max.X ||
				Center.Y + HalfSize.Y < WorldBounds.Min.Y || Center.Y - HalfSize.Y > WorldBounds.Max.Y)
			{
				continue;
			}
			OutMinX = FMath::Min(OutMinX, CellX);
			OutMinY = FMath::Min(OutMinY, CellY);
			OutMaxX = FMath::Max(OutMaxX, CellX);
			OutMaxY = FMath::Max(OutMaxY, CellY);
			const bool bPreviouslyProjected = !IsStaticBlockedCell(CellX, CellY);
			const bool bProjected = SampleSingleCell(NavSys, CellX, CellY);
			if (bProjected != bPreviouslyProjected)
			{
				ProjectedCellCount += bProjected ? 1 : -1;
			}
		}
	}

	if (ProjectedCellCount == 0)
	{
		FillFlatFallback();
		MarkWholeMap();
		UE_LOG(LogTcn, Warning, TEXT("[FTcnRecastNavProvider] No projections remain on refresh. Using plane fallback."));
	}
	return OutMaxX >= OutMinX;
}

void FTcnRecastNavProvider::FillFlatFallback()
{
	ProjectedCellCount = 0;
	const int32 TotalCells = GridWidth * GridHeight;
	StaticBlockedMask.Init(0u, TotalCells);
	SurfaceHeightZ.Init(Board.Origin.Z, TotalCells);
	bHasValidNavMesh = false;
}

bool FTcnRecastNavProvider::SampleSingleCell(UNavigationSystemV1* NavSys, int32 CellX, int32 CellY)
{
	const int32 Idx = CellY * GridWidth + CellX;
	const double LocalX = TcnConstants::GridCenter(CellX, CellSize, PhysicalSize.X);
	const double LocalY = TcnConstants::GridCenter(CellY, CellSize, PhysicalSize.Y);
	const FVector QueryPoint = Board.AtHeight(FVector2D(LocalX, LocalY), Board.Origin.Z);

	FNavLocation ProjectedLoc;
	if (NavSys && NavSys->ProjectPointToNavigation(QueryPoint, ProjectedLoc, QueryExtent))
	{
		StaticBlockedMask[Idx] = 0u;
		SurfaceHeightZ[Idx] = ProjectedLoc.Location.Z;
		return true;
	}

	StaticBlockedMask[Idx] = 1u;
	SurfaceHeightZ[Idx] = Board.Origin.Z;
	return false;
}

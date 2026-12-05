// Copyright Tirefly. All Rights Reserved.

#include "TcnDebugDrawSubsystem.h"

#include "Core/TcnNavWorld.h"
#include "Core/TcnPathMap.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Subsystem/TcnNavSubsystem.h"

static TAutoConsoleVariable<int32> CVarTcnDebugEnable(
	TEXT("tcn.Debug.Enable"),
	0,
	TEXT("主开关：启用 TireflyCombatNavigation 3D 调试绘制（0=关闭，1=开启）。"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarTcnDebugGrid(
	TEXT("tcn.Debug.Grid"),
	0,
	TEXT("绘制 32cm 静态阻挡格与边界框（0=关闭，1=开启）。"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarTcnDebugFootprints(
	TEXT("tcn.Debug.Footprints"),
	0,
	TEXT("绘制单位碰撞圆与 4 档网格占位框（0=关闭，1=开启）。"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarTcnDebugPaths(
	TEXT("tcn.Debug.Paths"),
	1,
	TEXT("绘制单位局部 A* 路径（青色）与宏观路径（蓝色）（0=关闭，1=开启）。"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarTcnDebugVelocities(
	TEXT("tcn.Debug.Velocities"),
	0,
	TEXT("绘制单位当前速度与分离向量（0=关闭，1=开启）。"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarTcnDebugRetreatReview(
	TEXT("tcn.Debug.RetreatReview"),
	1,
	TEXT("绘制处于后退复核窗口的单位状态环与主轴方向（0=关闭，1=开启）。"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarTcnDebugDynamicWalls(
	TEXT("tcn.Debug.DynamicWalls"),
	1,
	TEXT("绘制动态障碍 OBB 墙体线框（0=关闭，1=开启）。"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarTcnDebugForcedMotion(
	TEXT("tcn.Debug.ForcedMotion"),
	1,
	TEXT("绘制击退/闪现/墙体推开的落点预约与抛物线轨迹（0=关闭，1=开启）。"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarTcnDebugPyramid(
	TEXT("tcn.Debug.Pyramid"),
	0,
	TEXT("绘制静态障碍金字塔 Layer0/1/2（0=关闭，1=Layer0，2=Layer1，3=Layer2）。"),
	ECVF_Default);

void UTcnDebugDrawSubsystem::Tick(float DeltaTime)
{
	if (!IsAnyDebugDrawEnabled())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const UTcnNavSubsystem* NavSubsystem = World->GetSubsystem<UTcnNavSubsystem>();
	if (!NavSubsystem)
	{
		return;
	}

	TArray<FTcnNavWorldHandle> WorldHandles;
	NavSubsystem->GetActiveWorldHandles(WorldHandles);
	for (const FTcnNavWorldHandle& Handle : WorldHandles)
	{
		if (const FTcnNavWorld* NavWorld = NavSubsystem->FindNavWorldNative(Handle))
		{
			DrawNavWorld(World, *NavWorld, NavSubsystem->GetWorldBoardOrigin(Handle));
		}
	}
}

TStatId UTcnDebugDrawSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTcnDebugDrawSubsystem, STATGROUP_Tickables);
}

ETickableTickType UTcnDebugDrawSubsystem::GetTickableTickType() const
{
	return ETickableTickType::Conditional;
}

bool UTcnDebugDrawSubsystem::IsTickable() const
{
	return IsAnyDebugDrawEnabled();
}

bool UTcnDebugDrawSubsystem::IsAnyDebugDrawEnabled()
{
	return CVarTcnDebugEnable.GetValueOnAnyThread() != 0;
}

void UTcnDebugDrawSubsystem::DrawNavWorld(
	UWorld* World,
	const FTcnNavWorld& NavWorld,
	const FVector& BoardOrigin) const
{
#if ENABLE_DRAW_DEBUG
	const FTcnPathMap& PathMap = NavWorld.GetPathMap();
	const ITcnStaticNavProvider* Provider = NavWorld.GetStaticProvider();
	const double CellSize = PathMap.GetCellSize();
	const int32 GridW = PathMap.GetWidth();
	const int32 GridH = PathMap.GetHeight();
	const double BaseZ = BoardOrigin.Z + 8.0;

	auto SampleZ = [Provider, BaseZ](double LocalX, double LocalY) -> double
	{
		return (Provider ? Provider->SampleSurfaceHeightZ(LocalX, LocalY) : BaseZ) + 8.0;
	};

	// 1. 棋盘外框与静态阻挡格
	if (CVarTcnDebugGrid.GetValueOnGameThread() != 0)
	{
		const double WorldW = static_cast<double>(GridW) * CellSize;
		const double WorldH = static_cast<double>(GridH) * CellSize;
		const FVector Center(BoardOrigin.X + WorldW * 0.5, BoardOrigin.Y + WorldH * 0.5, BaseZ);
		const FVector Extent(WorldW * 0.5, WorldH * 0.5, 4.0);
		DrawDebugBox(World, Center, Extent, FColor(120, 140, 160), false, -1.0f, 0, 2.0f);

		const FVector CellExtent(CellSize * 0.45, CellSize * 0.45, 4.0);
		for (int32 Y = 0; Y < GridH; ++Y)
		{
			for (int32 X = 0; X < GridW; ++X)
			{
				if (!PathMap.IsCellStaticBlocked(X, Y))
				{
					continue;
				}
				const double Lx = (static_cast<double>(X) + 0.5) * CellSize;
				const double Ly = (static_cast<double>(Y) + 0.5) * CellSize;
				DrawDebugBox(
					World,
					FVector(BoardOrigin.X + Lx, BoardOrigin.Y + Ly, SampleZ(Lx, Ly)),
					CellExtent,
					FColor(210, 60, 60),
					false,
					-1.0f,
					0,
					1.5f);
			}
		}
	}

	// 2. 金字塔层
	const int32 PyrLevelCfg = CVarTcnDebugPyramid.GetValueOnGameThread();
	if (PyrLevelCfg >= 1 && PyrLevelCfg <= 3)
	{
		const int32 Level = PyrLevelCfg - 1;
		const int32 Pw = PathMap.GetPyramidWidth(Level);
		const int32 Ph = PathMap.GetPyramidHeight(Level);
		const TArray<uint8>& Layer = PathMap.GetPyramidLayer(Level);
		const double Scale = static_cast<double>(1 << (Level + 1)) * CellSize;
		const FVector Extent(Scale * 0.48, Scale * 0.48, 3.0);
		for (int32 Y = 0; Y < Ph; ++Y)
		{
			for (int32 X = 0; X < Pw; ++X)
			{
				if (Layer[Y * Pw + X] == 0u)
				{
					continue;
				}
				const double Lx = (static_cast<double>(X) + 0.5) * Scale;
				const double Ly = (static_cast<double>(Y) + 0.5) * Scale;
				DrawDebugBox(
					World,
					FVector(BoardOrigin.X + Lx, BoardOrigin.Y + Ly, BaseZ + 12.0),
					Extent,
					FColor(180, 120, 255),
					false,
					-1.0f,
					0,
					1.5f);
			}
		}
	}

	// 3. 动态墙 OBB
	if (CVarTcnDebugDynamicWalls.GetValueOnGameThread() != 0)
	{
		for (const FTcnDynamicWallRecord& Wall : PathMap.GetDynamicWalls())
		{
			if (!Wall.bActive)
			{
				continue;
			}
			const FVector Center(
				BoardOrigin.X + Wall.CenterX,
				BoardOrigin.Y + Wall.CenterY,
				SampleZ(Wall.CenterX, Wall.CenterY) + 24.0);
			const double YawRad = FMath::Atan2(Wall.TangentY, Wall.TangentX);
			const FQuat Rot = FQuat(FVector::UpVector, YawRad);
			const FVector Extent(Wall.Length * 0.5, Wall.Thickness * 0.5, 24.0);
			DrawDebugBox(World, Center, Extent, Rot, FColor(255, 140, 40), false, -1.0f, 0, 2.5f);
		}
	}

	const bool bDrawFootprints = CVarTcnDebugFootprints.GetValueOnGameThread() != 0;
	const bool bDrawPaths = CVarTcnDebugPaths.GetValueOnGameThread() != 0;
	const bool bDrawVel = CVarTcnDebugVelocities.GetValueOnGameThread() != 0;
	const bool bDrawReview = CVarTcnDebugRetreatReview.GetValueOnGameThread() != 0;
	const bool bDrawForced = CVarTcnDebugForcedMotion.GetValueOnGameThread() != 0;

	const TArray<FTcnUnitRecord>& Units = NavWorld.GetUnits();
	for (const FTcnUnitRecord& Unit : Units)
	{
		if (!Unit.bActive)
		{
			continue;
		}

		const FVector UnitPos(BoardOrigin.X + Unit.X, BoardOrigin.Y + Unit.Y, Unit.Z + 10.0);

		// 4. 单位碰撞圆与占位网格框
		if (bDrawFootprints)
		{
			const FColor CircleColor = Unit.bIsBypassing ? FColor(255, 200, 60) : FColor(80, 220, 120);
			DrawDebugCircle(
				World,
				UnitPos,
				static_cast<float>(Unit.CollisionRadius),
				20,
				CircleColor,
				false,
				-1.0f,
				0,
				2.0f,
				FVector(1.0, 0.0, 0.0),
				FVector(0.0, 1.0, 0.0),
				false);
		}

		// 5. 局部路径与宏观路径
		if (bDrawPaths)
		{
			if (Unit.MacroPath.Num() > 0)
			{
				FVector Prev = UnitPos + FVector(0.0, 0.0, 6.0);
				for (const FTcnWaypoint2D& Wp : Unit.MacroPath)
				{
					const FVector Next(BoardOrigin.X + Wp.X, BoardOrigin.Y + Wp.Y, SampleZ(Wp.X, Wp.Y) + 6.0);
					DrawDebugLine(World, Prev, Next, FColor(70, 140, 255), false, -1.0f, 0, 1.5f);
					Prev = Next;
				}
			}
			if (Unit.LocalPath.Num() > 0)
			{
				FVector Prev = UnitPos + FVector(0.0, 0.0, 12.0);
				for (const FTcnWaypoint2D& Wp : Unit.LocalPath)
				{
					const FVector Next(BoardOrigin.X + Wp.X, BoardOrigin.Y + Wp.Y, SampleZ(Wp.X, Wp.Y) + 12.0);
					DrawDebugLine(World, Prev, Next, FColor(0, 240, 230), false, -1.0f, 0, 2.5f);
					Prev = Next;
				}
			}
		}

		// 6. 速度与分离向量
		if (bDrawVel)
		{
			const FVector VelEnd = UnitPos + FVector(Unit.Vx * 0.25, Unit.Vy * 0.25, 0.0);
			DrawDebugDirectionalArrow(World, UnitPos, VelEnd, 18.0f, FColor(255, 255, 80), false, -1.0f, 0, 2.0f);
			if (FMath::Abs(Unit.SepX) + FMath::Abs(Unit.SepY) > 1.0)
			{
				const FVector SepEnd = UnitPos + FVector(Unit.SepX * 0.25, Unit.SepY * 0.25, 0.0);
				DrawDebugDirectionalArrow(World, UnitPos, SepEnd, 14.0f, FColor(255, 80, 180), false, -1.0f, 0, 1.5f);
			}
		}

		// 7. 后退复核窗口
		if (bDrawReview && Unit.RetreatReview.bActive)
		{
			const FColor RingColor = (Unit.RetreatReview.Phase == ETcnRetreatReviewPhase::Allowed)
				? FColor(255, 90, 90)
				: FColor(255, 220, 40);
			DrawDebugCircle(
				World,
				UnitPos + FVector(0.0, 0.0, 18.0),
				static_cast<float>(Unit.CollisionRadius + 14.0),
				24,
				RingColor,
				false,
				-1.0f,
				0,
				3.0f,
				FVector(1.0, 0.0, 0.0),
				FVector(0.0, 1.0, 0.0),
				false);
		}

		// 8. 强制位移落点预约与抛物线
		if (bDrawForced && Unit.ForcedMotion.bActive)
		{
			const FVector EndPos(
				BoardOrigin.X + Unit.ForcedMotion.EndX,
				BoardOrigin.Y + Unit.ForcedMotion.EndY,
				SampleZ(Unit.ForcedMotion.EndX, Unit.ForcedMotion.EndY));
			DrawDebugLine(World, UnitPos, EndPos, FColor(255, 110, 240), false, -1.0f, 0, 2.5f);
			DrawDebugCircle(
				World,
				EndPos,
				static_cast<float>(Unit.CollisionRadius),
				16,
				FColor(255, 110, 240),
				false,
				-1.0f,
				0,
				2.5f,
				FVector(1.0, 0.0, 0.0),
				FVector(0.0, 1.0, 0.0),
				false);
		}
	}
#endif
}

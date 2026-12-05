// Copyright Tirefly. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "Blueprint/TcnBlueprintLibrary.h"
#include "Component/TcnNavSyncComponent.h"
#include "Data/TcnNavTuningDataAsset.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "StaticProvider/TcnRecastNavProvider.h"
#include "Subsystem/TcnNavSubsystem.h"
#include "TcnDebugDrawSubsystem.h"
#include "Types/TcnConstants.h"

namespace TcnPhase2TestHelpers
{
	struct FScopedTestWorld
	{
		UWorld* World = nullptr;

		FScopedTestWorld()
		{
			const UWorld::InitializationValues IVS = UWorld::InitializationValues()
				.AllowAudioPlayback(false)
				.CreatePhysicsScene(false)
				.RequiresHitProxies(false)
				.CreateNavigation(false)
				.CreateAISystem(false)
				.ShouldSimulatePhysics(false)
				.EnableTraceCollision(false);

			// UWorld::CreateWorld 内部已调用 InitializeNewWorld，传入 IVS 避免二次初始化导致 WorldSettings 命名冲突
			World = UWorld::CreateWorld(
				EWorldType::Game,
				false,
				TEXT("TcnPhase2TestWorld"),
				nullptr,
				true,
				ERHIFeatureLevel::Num,
				&IVS);
		}

		~FScopedTestWorld()
		{
			if (World)
			{
				World->RemoveFromRoot();
				World->DestroyWorld(false);
				World = nullptr;
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTcnPhase2MultiWorldAndOriginTest,
	"TireflyCombatNavigation.Phase2.MultiWorldAndOrigin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTcnPhase2MultiWorldAndOriginTest::RunTest(const FString& Parameters)
{
	TcnPhase2TestHelpers::FScopedTestWorld Scoped;
	TestNotNull(TEXT("Scoped test world created"), Scoped.World);
	if (!Scoped.World)
	{
		return false;
	}

	UTcnNavSubsystem* Subsystem = Scoped.World->GetSubsystem<UTcnNavSubsystem>();
	TestNotNull(TEXT("UTcnNavSubsystem exists"), Subsystem);
	if (!Subsystem)
	{
		return false;
	}

	FTcnWorldInitParams ParamsA;
	ParamsA.Config.GridWidth = 24;
	ParamsA.Config.GridHeight = 20;
	ParamsA.Config.CellSize = 32.0;
	ParamsA.BoardOrigin = FVector(1000.0, -500.0, 120.0);
	ParamsA.bUseRecastNavMesh = false;

	FTcnWorldInitParams ParamsB = ParamsA;
	ParamsB.BoardOrigin = FVector(-2000.0, 800.0, 50.0);

	const FTcnNavWorldHandle WorldA = Subsystem->CreateNavWorld(ParamsA);
	const FTcnNavWorldHandle WorldB = Subsystem->CreateNavWorld(ParamsB);
	Subsystem->SetNavWorldAutoTick(WorldA, false);
	Subsystem->SetNavWorldAutoTick(WorldB, false);

	TestTrue(TEXT("WorldA handle valid"), UTcnBlueprintLibrary::IsNavWorldHandleValid(WorldA));
	TestTrue(TEXT("WorldB handle valid"), UTcnBlueprintLibrary::IsNavWorldHandleValid(WorldB));
	TestFalse(TEXT("WorldA != WorldB"), UTcnBlueprintLibrary::EqualEqual_NavWorldHandle(WorldA, WorldB));

	// 世界坐标注册与快照平移一致性
	FTcnUnitSpawnParams SpawnA;
	SpawnA.X = ParamsA.BoardOrigin.X + 200.0;
	SpawnA.Y = ParamsA.BoardOrigin.Y + 300.0;
	SpawnA.CollisionRadius = 28.0;
	SpawnA.MoveSpeed = 240.0;
	const FTcnUnitHandle UnitA = Subsystem->RegisterUnit(WorldA, SpawnA);
	TestTrue(TEXT("UnitA registered"), UTcnBlueprintLibrary::IsUnitHandleValid(UnitA));

	const FTcnUnitNavSnapshot SnapA = Subsystem->GetUnitSnapshot(WorldA, UnitA);
	TestTrue(TEXT("SnapA.X matches WorldOrigin+200"), FMath::IsNearlyEqual(SnapA.X, SpawnA.X, 0.1));
	TestTrue(TEXT("SnapA.Y matches WorldOrigin+300"), FMath::IsNearlyEqual(SnapA.Y, SpawnA.Y, 0.1));
	TestTrue(TEXT("SnapA.Z matches BoardOrigin.Z"), FMath::IsNearlyEqual(SnapA.Z, ParamsA.BoardOrigin.Z, 0.1));

	// 向世界 A 下达目标移动并步进，验证世界 B 帧数不受影响
	Subsystem->SetUnitMoveGoal(WorldA, UnitA, FVector2D(ParamsA.BoardOrigin.X + 520.0, ParamsA.BoardOrigin.Y + 300.0));
	for (int32 Step = 0; Step < 30; ++Step)
	{
		Subsystem->StepNavWorldFixedFrame(WorldA);
	}
	TestEqual(TEXT("WorldA stepped 30 frames"), Subsystem->GetWorldFrameCount(WorldA), 30);
	TestEqual(TEXT("WorldB still at frame 0"), Subsystem->GetWorldFrameCount(WorldB), 0);

	const FTcnUnitNavSnapshot AfterA = Subsystem->GetUnitSnapshot(WorldA, UnitA);
	TestTrue(TEXT("UnitA moved toward goal in world X"), AfterA.X > SnapA.X + 100.0);

	// 销毁世界 A 后旧句柄应立刻失效，重新创建后代际不同
	Subsystem->DestroyNavWorld(WorldA);
	TestFalse(TEXT("WorldA invalid after destroy"), Subsystem->IsNavWorldValid(WorldA));
	TestTrue(TEXT("WorldB still valid"), Subsystem->IsNavWorldValid(WorldB));

	const FTcnNavWorldHandle WorldA2 = Subsystem->CreateNavWorld(ParamsA);
	TestTrue(TEXT("Reallocated WorldA2 valid"), Subsystem->IsNavWorldValid(WorldA2));
	TestFalse(TEXT("WorldA2 generation differs from stale WorldA"), UTcnBlueprintLibrary::EqualEqual_NavWorldHandle(WorldA, WorldA2));

	Subsystem->DestroyNavWorld(WorldA2);
	Subsystem->DestroyNavWorld(WorldB);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTcnPhase2RecastFallbackAndSyncTest,
	"TireflyCombatNavigation.Phase2.RecastFallbackAndSync",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTcnPhase2RecastFallbackAndSyncTest::RunTest(const FString& Parameters)
{
	TcnPhase2TestHelpers::FScopedTestWorld Scoped;
	if (!Scoped.World)
	{
		return false;
	}

	UTcnNavSubsystem* Subsystem = Scoped.World->GetSubsystem<UTcnNavSubsystem>();
	TestNotNull(TEXT("UTcnNavSubsystem exists"), Subsystem);
	if (!Subsystem)
	{
		return false;
	}

	// 无 NavMesh 场景启用 bUseRecastNavMesh=true 时应优雅回退为平地且不崩溃
	FTcnWorldInitParams RecastParams;
	RecastParams.Config.GridWidth = 16;
	RecastParams.Config.GridHeight = 16;
	RecastParams.Config.CellSize = 32.0;
	RecastParams.BoardOrigin = FVector(300.0, 400.0, 88.0);
	RecastParams.bUseRecastNavMesh = true;

	const FTcnNavWorldHandle WorldHandle = Subsystem->CreateNavWorld(RecastParams);
	Subsystem->SetNavWorldAutoTick(WorldHandle, false);
	TestTrue(TEXT("Recast fallback world created"), Subsystem->IsNavWorldValid(WorldHandle));

	// 局部刷新无 NavMesh 时亦安全无崩
	Subsystem->RefreshStaticNavBounds(
		WorldHandle,
		FBox(FVector(300.0, 400.0, 0.0), FVector(600.0, 700.0, 200.0)));

	// 测试 UTcnNavTuningDataAsset 热更新
	UTcnNavTuningDataAsset* TuningAsset = NewObject<UTcnNavTuningDataAsset>();
	TuningAsset->Tuning.MinWait = 0.75;
	TuningAsset->Tuning.MaxWait = 2.25;
	Subsystem->ApplyTuningDataAsset(WorldHandle, TuningAsset);

	// 注册单位并测试 UTcnNavSyncComponent 位置/朝向同步
	FTcnUnitSpawnParams Spawn;
	Spawn.X = RecastParams.BoardOrigin.X + 128.0;
	Spawn.Y = RecastParams.BoardOrigin.Y + 128.0;
	Spawn.CollisionRadius = 24.0;
	Spawn.MoveSpeed = 240.0;
	const FTcnUnitHandle UnitHandle = Subsystem->RegisterUnit(WorldHandle, Spawn);

	AActor* DummyActor = Scoped.World->SpawnActor<AActor>();
	TestNotNull(TEXT("DummyActor spawned"), DummyActor);
	if (DummyActor)
	{
		USceneComponent* RootComp = NewObject<USceneComponent>(DummyActor);
		DummyActor->SetRootComponent(RootComp);
		RootComp->RegisterComponent();

		UTcnNavSyncComponent* SyncComp = NewObject<UTcnNavSyncComponent>(DummyActor);
		SyncComp->VisualZOffset = 40.0f;
		SyncComp->RegisterComponent();
		SyncComp->BindToNavUnit(WorldHandle, UnitHandle);

		TestTrue(TEXT("SyncComp bound"), SyncComp->IsBoundToNavUnit());
		const FVector SyncedLoc = DummyActor->GetActorLocation();
		TestTrue(TEXT("Actor X synced to unit"), FMath::IsNearlyEqual(SyncedLoc.X, Spawn.X, 0.5));
		TestTrue(TEXT("Actor Y synced to unit"), FMath::IsNearlyEqual(SyncedLoc.Y, Spawn.Y, 0.5));
		TestTrue(TEXT("Actor Z synced to BoardOriginZ + VisualZOffset"), FMath::IsNearlyEqual(SyncedLoc.Z, RecastParams.BoardOrigin.Z + 40.0, 0.5));

		// 验证自动 Tick 累加器半帧插值
		Subsystem->SetUnitMoveGoal(WorldHandle, UnitHandle, FVector2D(RecastParams.BoardOrigin.X + 400.0, RecastParams.BoardOrigin.Y + 128.0));
		Subsystem->SetNavWorldAutoTick(WorldHandle, true);
		Subsystem->Tick(static_cast<float>(TcnConstants::LogicDt * 1.5));

		const FTcnUnitInterpolatedPose InterpPose = Subsystem->GetUnitInterpolatedPose(WorldHandle, UnitHandle);
		TestTrue(TEXT("Interpolated pose valid"), InterpPose.Handle.IsValid());
		TestTrue(TEXT("Interpolated X advanced"), InterpPose.Location.X > Spawn.X);
	}

	// DebugDraw 默认关闭
	TestFalse(TEXT("DebugDraw disabled by default"), UTcnDebugDrawSubsystem::IsAnyDebugDrawEnabled());

	Subsystem->DestroyNavWorld(WorldHandle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTcnPhase2ForcedMotionAndWallEventsTest,
	"TireflyCombatNavigation.Phase2.ForcedMotionAndWall",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTcnPhase2ForcedMotionAndWallEventsTest::RunTest(const FString& Parameters)
{
	TcnPhase2TestHelpers::FScopedTestWorld Scoped;
	if (!Scoped.World)
	{
		return false;
	}

	UTcnNavSubsystem* Subsystem = Scoped.World->GetSubsystem<UTcnNavSubsystem>();
	if (!Subsystem)
	{
		return false;
	}

	FTcnWorldInitParams Params;
	Params.Config.GridWidth = 24;
	Params.Config.GridHeight = 24;
	Params.Config.CellSize = 32.0;
	Params.BoardOrigin = FVector(500.0, 500.0, 20.0);
	Params.bUseRecastNavMesh = false;

	const FTcnNavWorldHandle WorldHandle = Subsystem->CreateNavWorld(Params);
	Subsystem->SetNavWorldAutoTick(WorldHandle, false);

	FTcnUnitSpawnParams Spawn;
	Spawn.X = Params.BoardOrigin.X + 320.0;
	Spawn.Y = Params.BoardOrigin.Y + 320.0;
	Spawn.CollisionRadius = 24.0;
	const FTcnUnitHandle UnitHandle = Subsystem->RegisterUnit(WorldHandle, Spawn);

	// 放置一堵覆盖该单位的动态墙，验证单位被推开
	FTcnDynamicWallParams WallParams;
	WallParams.CenterX = Spawn.X;
	WallParams.CenterY = Spawn.Y;
	WallParams.NormalX = 1.0;
	WallParams.NormalY = 0.0;
	WallParams.HalfLength = 80.0;
	WallParams.HalfThickness = 24.0;
	WallParams.Duration = 3.0;
	const FTcnDynamicWallHandle WallHandle = Subsystem->AddDynamicWall(WorldHandle, WallParams);
	TestTrue(TEXT("DynamicWall handle valid"), UTcnBlueprintLibrary::IsDynamicWallHandleValid(WallHandle));

	for (int32 Step = 0; Step < 20; ++Step)
	{
		Subsystem->StepNavWorldFixedFrame(WorldHandle);
	}

	const FTcnUnitNavSnapshot AfterWall = Subsystem->GetUnitSnapshot(WorldHandle, UnitHandle);
	const double DistMoved = FVector2D::Distance(
		FVector2D(AfterWall.X, AfterWall.Y),
		FVector2D(Spawn.X, Spawn.Y));
	TestTrue(TEXT("Unit pushed out of dynamic wall"), DistMoved > 30.0);
	TestEqual(TEXT("Forced motion settled"), AfterWall.ForcedMotionKind, ETcnForcedMotionKind::None);

	// 验证动态属性更新接口与 BlueprintLibrary 边到边距离计算
	FTcnUnitDynamicStats NewStats;
	NewStats.MoveSpeed = 300.0;
	NewStats.EngageRange = 120.0;
	NewStats.bUpdateHoldPosition = true;
	NewStats.bHoldPosition = false;
	Subsystem->UpdateUnitDynamicStats(WorldHandle, UnitHandle, NewStats);

	const double EdgeDist = UTcnBlueprintLibrary::ComputeEdgeDistance2D(
		FVector(0.0, 0.0, 0.0), 30.0, FVector(100.0, 0.0, 0.0), 20.0);
	TestTrue(TEXT("EdgeDistance2D == 50"), FMath::IsNearlyEqual(EdgeDist, 50.0, 0.01));
	TestTrue(TEXT("HasNavFlag bit 1"), UTcnBlueprintLibrary::HasNavFlag(3, 1));
	TestFalse(TEXT("HasNavFlag bit 4 false"), UTcnBlueprintLibrary::HasNavFlag(3, 4));

	Subsystem->DestroyNavWorld(WorldHandle);
	return true;
}

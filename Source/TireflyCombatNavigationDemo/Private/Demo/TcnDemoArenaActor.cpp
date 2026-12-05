// Copyright Tirefly. All Rights Reserved.

#include "Demo/TcnDemoArenaActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/TcnNavWorld.h"
#include "Core/TcnPathMap.h"
#include "Core/TcnUnitRecord.h"
#include "Demo/TcnDemoPlayerController.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UI/STcnDemoHudWidget.h"
#include "Widgets/SWeakWidget.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Subsystem/TcnNavSubsystem.h"
#include "TcnDemoLogChannel.h"
#include "Types/TcnConstants.h"

namespace
{
	constexpr double ArenaWorldW = static_cast<double>(TcnConstants::DefaultGridWidth) * TcnConstants::DefaultCellSize;
	constexpr double ArenaWorldH = static_cast<double>(TcnConstants::DefaultGridHeight) * TcnConstants::DefaultCellSize;

	FLinearColor FromHexSRGB(uint8 R, uint8 G, uint8 B)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B, 255));
	}
}

ATcnDemoArenaActor::ATcnDemoArenaActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	ArenaRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ArenaRoot"));
	SetRootComponent(ArenaRoot);
}

void ATcnDemoArenaActor::BeginPlay()
{
	Super::BeginPlay();

	EnsureBasicAssetsLoaded();
	BuildFloorMesh();

	UWorld* World = GetWorld();
	UTcnNavSubsystem* NavSub = World ? World->GetSubsystem<UTcnNavSubsystem>() : nullptr;
	if (!NavSub)
	{
		UE_LOG(LogTcnDemo, Error, TEXT("ATcnDemoArenaActor::BeginPlay failed to obtain UTcnNavSubsystem."));
		return;
	}

	const FVector BoardOrigin = GetActorLocation() - FVector(ArenaWorldW * 0.5, ArenaWorldH * 0.5, 0.0);
	CombatRules.Initialize(NavSub, BoardOrigin);
	LoadScenario(DefaultScenario, false);
	MountDemoHud();
}

void ATcnDemoArenaActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnmountDemoHud();
	ClearAllUnitVisuals();
	ClearAllWallVisuals();
	CombatRules.Shutdown();
	Super::EndPlay(EndPlayReason);
}

void ATcnDemoArenaActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const double RawDt = FMath::Min(0.1, static_cast<double>(DeltaTime));
	if (CombatRules.GetSimMode() == ETcnDemoSimMode::Running)
	{
		FixedAccumulator += RawDt * TimeScale;
		int32 SubSteps = 0;
		while (FixedAccumulator >= TcnConstants::LogicDt && SubSteps < 8)
		{
			CombatRules.StepLogicFrame();
			FixedAccumulator -= TcnConstants::LogicDt;
			++SubSteps;
			if (CombatRules.GetSimMode() != ETcnDemoSimMode::Running)
			{
				break;
			}
		}
		if (SubSteps >= 8)
		{
			FixedAccumulator = 0.0;
		}
	}
	else
	{
		FixedAccumulator = 0.0;
	}

	CombatRules.TickVisualEffects(RawDt);
	SyncUnitVisuals();
	SyncDynamicWallVisuals();
	SyncProjectileVisuals();
	DrawArenaGridAndEffects();
	DrawDebugOverlays();
}

void ATcnDemoArenaActor::LoadScenario(ETcnDemoScenarioId ScenarioId, bool bKeepTeamStats)
{
	FixedAccumulator = 0.0;
	ClearAllUnitVisuals();
	ClearAllWallVisuals();
	CombatRules.LoadScenario(ScenarioId, bKeepTeamStats);
	RebuildStaticObstacleMeshes();
	SyncUnitVisuals();
}

void ATcnDemoArenaActor::StartTest()
{
	CombatRules.StartTest();
}

void ATcnDemoArenaActor::PauseTest()
{
	CombatRules.PauseTest();
}

void ATcnDemoArenaActor::ResumeTest()
{
	CombatRules.ResumeTest();
}

void ATcnDemoArenaActor::ResetTest()
{
	FixedAccumulator = 0.0;
	ClearAllUnitVisuals();
	ClearAllWallVisuals();
	CombatRules.ResetTest();
	RebuildStaticObstacleMeshes();
	SyncUnitVisuals();
}

void ATcnDemoArenaActor::StepSingleFrame()
{
	if (CombatRules.GetSimMode() == ETcnDemoSimMode::Setup)
	{
		CombatRules.StartTest();
		CombatRules.PauseTest();
	}
	if (CombatRules.GetSimMode() == ETcnDemoSimMode::Paused)
	{
		CombatRules.StepLogicFrame();
		SyncUnitVisuals();
		SyncDynamicWallVisuals();
		SyncProjectileVisuals();
	}
}

void ATcnDemoArenaActor::SetTimeScale(double NewScale)
{
	TimeScale = FMath::Clamp(NewScale, 0.25, 4.0);
}

int32 ATcnDemoArenaActor::SpawnUnitDefault(ETcnDemoTeam Team, ETcnDemoArchetype Archetype)
{
	const int32 NewId = CombatRules.SpawnUnitDefaultPosition(Team, Archetype);
	SyncUnitVisuals();
	return NewId;
}

void ATcnDemoArenaActor::DeleteSelectedUnits()
{
	CombatRules.DeleteSelectedUnits();
	SyncUnitVisuals();
}

void ATcnDemoArenaActor::ApplyTuning(const FTcnNavTuningParams& NewTuning)
{
	CombatRules.ApplyTuning(NewTuning);
}

void ATcnDemoArenaActor::RestoreDefaultTuning()
{
	CombatRules.RestoreDefaultTuning();
}

void ATcnDemoArenaActor::ApplyPureWc3Tuning()
{
	CombatRules.ApplyPureWc3Tuning();
}

void ATcnDemoArenaActor::UpdateTeamUnitStats(ETcnDemoTeam Team, ETcnDemoArchetype Archetype, const FTcnDemoUnitStats& NewStats)
{
	CombatRules.UpdateTeamUnitStats(Team, Archetype, NewStats);
}

bool ATcnDemoArenaActor::GetUnitRenderLocation(int32 UnitId, FVector& OutLocation) const
{
	FTcnUnitInterpolatedPose Pose;
	if (CombatRules.GetUnitInterpolatedPose(UnitId, Pose))
	{
		OutLocation = Pose.Location;
		return true;
	}
	return false;
}

bool ATcnDemoArenaActor::IsPointerOverHud() const
{
	return HudWidget.IsValid() && HudWidget->IsPointerOverInteractiveArea();
}

void ATcnDemoArenaActor::MountDemoHud()
{
	if (HudWidget.IsValid() || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	HudWidget = SNew(STcnDemoHudWidget).ArenaActor(this);
	GEngine->GameViewport->AddViewportWidgetContent(
		SAssignNew(HudViewportContainer, SWeakWidget).PossiblyNullContent(HudWidget.ToSharedRef()),
		10);

	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (!PC->IsA<ATcnDemoPlayerController>())
			{
				FInputModeGameAndUI InputMode;
				InputMode.SetHideCursorDuringCapture(false);
				InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
				PC->SetInputMode(InputMode);
				PC->SetShowMouseCursor(true);
			}
		}
	}
}

void ATcnDemoArenaActor::UnmountDemoHud()
{
	if (GEngine && GEngine->GameViewport && HudViewportContainer.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(HudViewportContainer.ToSharedRef());
	}
	HudViewportContainer.Reset();
	HudWidget.Reset();
}

void ATcnDemoArenaActor::EnsureBasicAssetsLoaded()
{
	if (!CubeMesh)
	{
		CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}
	if (!CylinderMesh)
	{
		CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	}
	if (!SphereMesh)
	{
		SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	}
	if (!ConeMesh)
	{
		ConeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	}
	if (!PlaneMesh)
	{
		PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	}
	if (!BaseShapeMaterial)
	{
		BaseShapeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

	if (!MetalMid)
	{
		MetalMid = CreateColorMid(FromHexSRGB(184, 192, 204));
	}
	if (!DarkMid)
	{
		DarkMid = CreateColorMid(FromHexSRGB(42, 47, 56));
	}
	if (!BladeMid)
	{
		BladeMid = CreateColorMid(FromHexSRGB(230, 238, 248));
	}
	if (!RockMid)
	{
		RockMid = CreateColorMid(FromHexSRGB(92, 96, 102));
	}
	if (!RockCapMid)
	{
		RockCapMid = CreateColorMid(FromHexSRGB(67, 86, 59));
	}
	if (!BlueProjMid)
	{
		BlueProjMid = CreateColorMid(FromHexSRGB(124, 232, 255));
	}
	if (!RedProjMid)
	{
		RedProjMid = CreateColorMid(FromHexSRGB(255, 174, 66));
	}
}

UMaterialInstanceDynamic* ATcnDemoArenaActor::CreateColorMid(const FLinearColor& Color)
{
	if (!BaseShapeMaterial)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BaseShapeMaterial, this);
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
	}
	return Mid;
}

UStaticMeshComponent* ATcnDemoArenaActor::CreateProceduralMeshComponent(USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Material)
{
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
	Comp->SetupAttachment(Parent ? Parent : ArenaRoot.Get());
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetCastShadow(true);
	if (Mesh)
	{
		Comp->SetStaticMesh(Mesh);
	}
	if (Material)
	{
		Comp->SetMaterial(0, Material);
	}
	Comp->RegisterComponent();
	return Comp;
}

void ATcnDemoArenaActor::BuildFloorMesh()
{
	if (FloorMeshComp || !PlaneMesh)
	{
		return;
	}
	UMaterialInstanceDynamic* FloorMid = CreateColorMid(FromHexSRGB(56, 78, 48));
	FloorMeshComp = CreateProceduralMeshComponent(ArenaRoot, PlaneMesh, FloorMid);
	FloorMeshComp->SetCastShadow(false);
	FloorMeshComp->SetRelativeLocation(FVector::ZeroVector);
	FloorMeshComp->SetRelativeScale3D(FVector(ArenaWorldW / 100.0, ArenaWorldH / 100.0, 1.0));
}

void ATcnDemoArenaActor::RebuildStaticObstacleMeshes()
{
	for (UStaticMeshComponent* Comp : ObstacleMeshComps)
	{
		if (Comp)
		{
			Comp->DestroyComponent();
		}
	}
	ObstacleMeshComps.Empty();

	if (!CubeMesh)
	{
		return;
	}

	const FVector BoardOrigin = CombatRules.GetBoardOrigin();
	const double CellSize = TcnConstants::DefaultCellSize;
	for (const FTcnDemoObstacleRect& Obs : CombatRules.GetStaticObstacles())
	{
		const double Width = static_cast<double>(Obs.MaxX - Obs.MinX + 1) * CellSize;
		const double Depth = static_cast<double>(Obs.MaxY - Obs.MinY + 1) * CellSize;
		const double LocalX = static_cast<double>(Obs.MinX + Obs.MaxX + 1) * 0.5 * CellSize;
		const double LocalY = static_cast<double>(Obs.MinY + Obs.MaxY + 1) * 0.5 * CellSize;
		constexpr double WallH = 88.0;

		UStaticMeshComponent* RockComp = CreateProceduralMeshComponent(ArenaRoot, CubeMesh, RockMid);
		RockComp->SetWorldLocation(FVector(BoardOrigin.X + LocalX, BoardOrigin.Y + LocalY, BoardOrigin.Z + WallH * 0.5));
		RockComp->SetWorldScale3D(FVector(FMath::Max(1.0, Width - 4.0) / 100.0, FMath::Max(1.0, Depth - 4.0) / 100.0, WallH / 100.0));
		ObstacleMeshComps.Add(RockComp);

		UStaticMeshComponent* CapComp = CreateProceduralMeshComponent(ArenaRoot, CubeMesh, RockCapMid);
		CapComp->SetWorldLocation(FVector(BoardOrigin.X + LocalX, BoardOrigin.Y + LocalY, BoardOrigin.Z + WallH + 4.0));
		CapComp->SetWorldScale3D(FVector(FMath::Max(1.0, Width - 10.0) / 100.0, FMath::Max(1.0, Depth - 10.0) / 100.0, 0.10));
		ObstacleMeshComps.Add(CapComp);
	}
}

void ATcnDemoArenaActor::ClearAllUnitVisuals()
{
	for (auto& Pair : UnitVisuals)
	{
		FUnitVisualEntry& Entry = Pair.Value;
		if (Entry.BodyComp) { Entry.BodyComp->DestroyComponent(); }
		if (Entry.HeadComp) { Entry.HeadComp->DestroyComponent(); }
		if (Entry.WeaponComp) { Entry.WeaponComp->DestroyComponent(); }
		if (Entry.ShieldComp) { Entry.ShieldComp->DestroyComponent(); }
		if (Entry.RootComp) { Entry.RootComp->DestroyComponent(); }
	}
	UnitVisuals.Empty();
}

void ATcnDemoArenaActor::ClearAllWallVisuals()
{
	for (auto& Pair : WallVisualMap)
	{
		if (Pair.Value.BodyComp) { Pair.Value.BodyComp->DestroyComponent(); }
		if (Pair.Value.CapComp) { Pair.Value.CapComp->DestroyComponent(); }
	}
	WallVisualMap.Empty();
}

void ATcnDemoArenaActor::CreateUnitVisual(const FTcnDemoUnitState& Unit)
{
	FUnitVisualEntry Entry;
	const bool bBlue = (Unit.Team == ETcnDemoTeam::Blue);
	Entry.BaseTeamColor = bBlue ? FromHexSRGB(43, 130, 246) : FromHexSRGB(232, 66, 63);
	Entry.TeamMid = CreateColorMid(Entry.BaseTeamColor);

	Entry.RootComp = NewObject<USceneComponent>(this);
	Entry.RootComp->SetupAttachment(ArenaRoot);
	Entry.RootComp->RegisterComponent();

	if (Unit.Archetype == ETcnDemoArchetype::Tank)
	{
		// 前排肉盾：厚重方形胸甲 + 圆柱头盔 + 正前方塔盾 + 战锤
		Entry.BodyComp = CreateProceduralMeshComponent(Entry.RootComp, CubeMesh, Entry.TeamMid);
		Entry.BodyComp->SetRelativeLocation(FVector(0.0, 0.0, 22.0));
		Entry.BodyComp->SetRelativeScale3D(FVector(0.34, 0.28, 0.34));

		Entry.HeadComp = CreateProceduralMeshComponent(Entry.RootComp, CylinderMesh, MetalMid);
		Entry.HeadComp->SetRelativeLocation(FVector(0.0, 0.0, 44.0));
		Entry.HeadComp->SetRelativeScale3D(FVector(0.24, 0.24, 0.14));

		Entry.ShieldComp = CreateProceduralMeshComponent(Entry.RootComp, CubeMesh, MetalMid);
		Entry.ShieldComp->SetRelativeLocation(FVector(19.0, -4.0, 22.0));
		Entry.ShieldComp->SetRelativeScale3D(FVector(0.06, 0.30, 0.32));

		Entry.WeaponComp = CreateProceduralMeshComponent(Entry.RootComp, CubeMesh, DarkMid);
		Entry.WeaponComp->SetRelativeLocation(FVector(16.0, 16.0, 24.0));
		Entry.WeaponComp->SetRelativeScale3D(FVector(0.18, 0.08, 0.08));
	}
	else if (Unit.Archetype == ETcnDemoArchetype::Melee)
	{
		// 近战输出：精干圆柱躯干 + 金属球头 + 长剑
		Entry.BodyComp = CreateProceduralMeshComponent(Entry.RootComp, CylinderMesh, Entry.TeamMid);
		Entry.BodyComp->SetRelativeLocation(FVector(0.0, 0.0, 18.0));
		Entry.BodyComp->SetRelativeScale3D(FVector(0.25, 0.25, 0.28));

		Entry.HeadComp = CreateProceduralMeshComponent(Entry.RootComp, SphereMesh, MetalMid);
		Entry.HeadComp->SetRelativeLocation(FVector(0.0, 0.0, 37.0));
		Entry.HeadComp->SetRelativeScale3D(FVector(0.18, 0.18, 0.18));

		Entry.WeaponComp = CreateProceduralMeshComponent(Entry.RootComp, CubeMesh, BladeMid);
		Entry.WeaponComp->SetRelativeLocation(FVector(20.0, 10.0, 20.0));
		Entry.WeaponComp->SetRelativeScale3D(FVector(0.28, 0.05, 0.035));
	}
	else
	{
		// 远程输出：尖顶圆锥兜帽 + 亮色球头 + 长枪
		Entry.BodyComp = CreateProceduralMeshComponent(Entry.RootComp, ConeMesh, Entry.TeamMid);
		Entry.BodyComp->SetRelativeLocation(FVector(0.0, 0.0, 18.0));
		Entry.BodyComp->SetRelativeScale3D(FVector(0.28, 0.28, 0.32));

		UMaterialInstanceDynamic* HeadMid = CreateColorMid(bBlue ? FromHexSRGB(137, 196, 255) : FromHexSRGB(255, 166, 158));
		Entry.HeadComp = CreateProceduralMeshComponent(Entry.RootComp, SphereMesh, HeadMid);
		Entry.HeadComp->SetRelativeLocation(FVector(0.0, 0.0, 36.0));
		Entry.HeadComp->SetRelativeScale3D(FVector(0.16, 0.16, 0.16));

		Entry.WeaponComp = CreateProceduralMeshComponent(Entry.RootComp, CylinderMesh, DarkMid);
		Entry.WeaponComp->SetRelativeLocation(FVector(18.0, 6.0, 22.0));
		Entry.WeaponComp->SetRelativeRotation(FRotator(90.0, 0.0, 0.0));
		Entry.WeaponComp->SetRelativeScale3D(FVector(0.05, 0.05, 0.32));
	}

	UnitVisuals.Add(Unit.UnitId, Entry);
}

void ATcnDemoArenaActor::SyncUnitVisuals()
{
	TSet<int32> AliveIds;
	for (const FTcnDemoUnitState& Unit : CombatRules.GetUnits())
	{
		if (!Unit.bAlive)
		{
			continue;
		}
		AliveIds.Add(Unit.UnitId);
		if (!UnitVisuals.Contains(Unit.UnitId))
		{
			CreateUnitVisual(Unit);
		}

		FUnitVisualEntry* Entry = UnitVisuals.Find(Unit.UnitId);
		FTcnUnitInterpolatedPose Pose;
		if (!Entry || !Entry->RootComp || !CombatRules.GetUnitInterpolatedPose(Unit.UnitId, Pose))
		{
			continue;
		}

		FVector RenderPos = Pose.Location;
		if (Unit.AttackAnimTimer > 0.0)
		{
			const double Lunge = FMath::Sin((Unit.AttackAnimTimer / 0.24) * UE_DOUBLE_PI) * 8.0;
			const double YawRad = FMath::DegreesToRadians(Pose.YawDegrees);
			RenderPos.X += FMath::Cos(YawRad) * Lunge;
			RenderPos.Y += FMath::Sin(YawRad) * Lunge;
		}

		Entry->RootComp->SetWorldLocation(RenderPos);
		Entry->RootComp->SetWorldRotation(FRotator(0.0, Pose.YawDegrees, 0.0));

		if (Entry->TeamMid)
		{
			const FLinearColor Tint = (Unit.HitFlashTimer > 0.0)
				? FMath::Lerp(Entry->BaseTeamColor, FLinearColor::White, 0.55f)
				: Entry->BaseTeamColor;
			Entry->TeamMid->SetVectorParameterValue(TEXT("Color"), Tint);
			Entry->TeamMid->SetVectorParameterValue(TEXT("BaseColor"), Tint);
		}
	}

	TArray<int32> DeadIds;
	for (const auto& Pair : UnitVisuals)
	{
		if (!AliveIds.Contains(Pair.Key))
		{
			DeadIds.Add(Pair.Key);
		}
	}
	for (int32 DeadId : DeadIds)
	{
		FUnitVisualEntry Entry;
		if (UnitVisuals.RemoveAndCopyValue(DeadId, Entry))
		{
			if (Entry.BodyComp) { Entry.BodyComp->DestroyComponent(); }
			if (Entry.HeadComp) { Entry.HeadComp->DestroyComponent(); }
			if (Entry.WeaponComp) { Entry.WeaponComp->DestroyComponent(); }
			if (Entry.ShieldComp) { Entry.ShieldComp->DestroyComponent(); }
			if (Entry.RootComp) { Entry.RootComp->DestroyComponent(); }
		}
	}
}

void ATcnDemoArenaActor::SyncDynamicWallVisuals()
{
	TSet<uint32> ActiveWallKeys;
	constexpr double WallHeight = 66.0;

	for (const FTcnDemoWallVisual& Wall : CombatRules.GetWallVisuals())
	{
		const uint32 Key = (static_cast<uint32>(Wall.Handle.Index) << 16) ^ static_cast<uint32>(Wall.Handle.Generation);
		ActiveWallKeys.Add(Key);

		FWallVisualEntry* Entry = WallVisualMap.Find(Key);
		if (!Entry)
		{
			FWallVisualEntry NewEntry;
			const bool bBlue = (Wall.Team == ETcnDemoTeam::Blue);
			NewEntry.BodyMid = CreateColorMid(bBlue ? FromHexSRGB(34, 153, 221) : FromHexSRGB(217, 83, 56));
			NewEntry.CapMid = CreateColorMid(bBlue ? FromHexSRGB(139, 233, 255) : FromHexSRGB(255, 179, 107));
			NewEntry.BodyComp = CreateProceduralMeshComponent(ArenaRoot, CubeMesh, NewEntry.BodyMid);
			NewEntry.CapComp = CreateProceduralMeshComponent(ArenaRoot, CubeMesh, NewEntry.CapMid);
			Entry = &WallVisualMap.Add(Key, NewEntry);
		}

		const double Age = Wall.Duration - Wall.Remaining;
		const double RiseT = FMath::Clamp(Age / 0.16, 0.05, 1.0);
		const double FadeT = (Wall.Remaining < 1.2) ? FMath::Clamp(Wall.Remaining / 1.2, 0.05, 1.0) : 1.0;
		const double CurrentH = WallHeight * RiseT * FadeT;
		const FRotator WallRot(0.0, FMath::RadiansToDegrees(Wall.NormalAngleRad), 0.0);

		if (Entry->BodyComp)
		{
			Entry->BodyComp->SetWorldLocation(FVector(Wall.WorldCenter.X, Wall.WorldCenter.Y, Wall.WorldCenter.Z + CurrentH * 0.5));
			Entry->BodyComp->SetWorldRotation(WallRot);
			Entry->BodyComp->SetWorldScale3D(FVector(Wall.Thickness / 100.0, Wall.Length / 100.0, CurrentH / 100.0));
		}
		if (Entry->CapComp)
		{
			Entry->CapComp->SetWorldLocation(FVector(Wall.WorldCenter.X, Wall.WorldCenter.Y, Wall.WorldCenter.Z + CurrentH + 2.5));
			Entry->CapComp->SetWorldRotation(WallRot);
			Entry->CapComp->SetWorldScale3D(FVector(FMath::Max(1.0, Wall.Thickness - 6.0) / 100.0, FMath::Max(1.0, Wall.Length - 6.0) / 100.0, 0.05));
		}
	}

	TArray<uint32> ExpiredKeys;
	for (const auto& Pair : WallVisualMap)
	{
		if (!ActiveWallKeys.Contains(Pair.Key))
		{
			ExpiredKeys.Add(Pair.Key);
		}
	}
	for (uint32 ExpiredKey : ExpiredKeys)
	{
		FWallVisualEntry Entry;
		if (WallVisualMap.RemoveAndCopyValue(ExpiredKey, Entry))
		{
			if (Entry.BodyComp) { Entry.BodyComp->DestroyComponent(); }
			if (Entry.CapComp) { Entry.CapComp->DestroyComponent(); }
		}
	}
}

void ATcnDemoArenaActor::SyncProjectileVisuals()
{
	const TArray<FTcnDemoProjectile>& Projs = CombatRules.GetProjectiles();
	while (ProjectilePool.Num() < Projs.Num())
	{
		UStaticMeshComponent* Orb = CreateProceduralMeshComponent(ArenaRoot, SphereMesh, BlueProjMid);
		Orb->SetCastShadow(false);
		Orb->SetWorldScale3D(FVector(0.11));
		ProjectilePool.Add(Orb);
	}

	for (int32 Idx = 0; Idx < ProjectilePool.Num(); ++Idx)
	{
		UStaticMeshComponent* Orb = ProjectilePool[Idx];
		if (!Orb)
		{
			continue;
		}
		if (Idx < Projs.Num() && Projs[Idx].bAlive)
		{
			Orb->SetVisibility(true);
			Orb->SetWorldLocation(Projs[Idx].WorldPos);
			Orb->SetMaterial(0, (Projs[Idx].Team == ETcnDemoTeam::Blue) ? BlueProjMid : RedProjMid);
		}
		else
		{
			Orb->SetVisibility(false);
		}
	}
}

void ATcnDemoArenaActor::DrawArenaGridAndEffects() const
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector Origin = CombatRules.GetBoardOrigin();
	const double ZLine = Origin.Z + 1.5;
	const FColor BorderColor(197, 162, 88);
	const FColor MidColor(230, 211, 153);
	const FColor GridColor(95, 118, 86);

	// 战场边界与中线
	const FVector P00(Origin.X, Origin.Y, ZLine);
	const FVector P10(Origin.X + ArenaWorldW, Origin.Y, ZLine);
	const FVector P11(Origin.X + ArenaWorldW, Origin.Y + ArenaWorldH, ZLine);
	const FVector P01(Origin.X, Origin.Y + ArenaWorldH, ZLine);
	DrawDebugLine(World, P00, P10, BorderColor, false, -1.0f, 0, 2.5f);
	DrawDebugLine(World, P10, P11, BorderColor, false, -1.0f, 0, 2.5f);
	DrawDebugLine(World, P11, P01, BorderColor, false, -1.0f, 0, 2.5f);
	DrawDebugLine(World, P01, P00, BorderColor, false, -1.0f, 0, 2.5f);
	DrawDebugLine(
		World,
		FVector(Origin.X + ArenaWorldW * 0.5, Origin.Y + 40.0, ZLine),
		FVector(Origin.X + ArenaWorldW * 0.5, Origin.Y + ArenaWorldH - 40.0, ZLine),
		MidColor, false, -1.0f, 0, 1.5f);

	// 战术辅助分格线（每 128cm 一条，保持画面干净）
	for (double X = 128.0; X < ArenaWorldW; X += 128.0)
	{
		DrawDebugLine(World, FVector(Origin.X + X, Origin.Y, Origin.Z + 0.8), FVector(Origin.X + X, Origin.Y + ArenaWorldH, Origin.Z + 0.8), GridColor, false, -1.0f, 0, 0.8f);
	}
	for (double Y = 128.0; Y < ArenaWorldH; Y += 128.0)
	{
		DrawDebugLine(World, FVector(Origin.X, Origin.Y + Y, Origin.Z + 0.8), FVector(Origin.X + ArenaWorldW, Origin.Y + Y, Origin.Z + 0.8), GridColor, false, -1.0f, 0, 0.8f);
	}

	// 单位脚底状态环：基础碰撞环 / 选中绿环 / 站桩橙环 / 复核青环
	const FVector AxisX(1.0, 0.0, 0.0);
	const FVector AxisY(0.0, 1.0, 0.0);
	for (const FTcnDemoUnitState& Unit : CombatRules.GetUnits())
	{
		if (!Unit.bAlive)
		{
			continue;
		}
		FTcnUnitInterpolatedPose Pose;
		if (!CombatRules.GetUnitInterpolatedPose(Unit.UnitId, Pose))
		{
			continue;
		}

		const FVector GroundPos(Pose.Location.X, Pose.Location.Y, Origin.Z + 2.0);
		const FColor TeamCol = (Unit.Team == ETcnDemoTeam::Blue) ? FColor(43, 130, 246) : FColor(232, 66, 63);
		DrawDebugCircle(World, GroundPos, static_cast<float>(Unit.CollisionRadius * 0.78), 20, TeamCol, false, -1.0f, 0, 1.5f, AxisX, AxisY, false);

		if (Unit.bSelected)
		{
			DrawDebugCircle(World, GroundPos + FVector(0.0, 0.0, 1.0), static_cast<float>(Unit.CollisionRadius * 1.02), 24, FColor(53, 255, 90), false, -1.0f, 0, 2.8f, AxisX, AxisY, false);
		}
		if (Unit.bIsAttackingStationary)
		{
			DrawDebugCircle(World, GroundPos + FVector(0.0, 0.0, 1.5), static_cast<float>(Unit.CollisionRadius * 0.62), 18, FColor(255, 184, 48), false, -1.0f, 0, 2.4f, AxisX, AxisY, false);
		}
		if (Pose.bInRetreatReview)
		{
			DrawDebugCircle(World, GroundPos + FVector(0.0, 0.0, 2.0), static_cast<float>(Unit.CollisionRadius * 0.88), 22, FColor(56, 232, 255), false, -1.0f, 0, 2.6f, AxisX, AxisY, false);
		}
	}

	// 瞬态视觉特效
	for (const FTcnDemoVfxEvent& Evt : CombatRules.GetVfxEvents())
	{
		const double T = FMath::Clamp(Evt.Age / FMath::Max(0.01, Evt.MaxAge), 0.0, 1.0);
		switch (Evt.Kind)
		{
		case ETcnDemoVfxKind::MoveOrder:
		case ETcnDemoVfxKind::AttackOrder:
		{
			const FColor Col = (Evt.Kind == ETcnDemoVfxKind::MoveOrder) ? FColor(58, 255, 108) : FColor(255, 69, 58);
			const float Radius = static_cast<float>(14.0 * (1.0 + T * 2.1));
			DrawDebugCircle(World, Evt.StartWorld, Radius, 20, Col, false, -1.0f, 0, 2.5f, AxisX, AxisY, false);
			break;
		}
		case ETcnDemoVfxKind::MeleeSwing:
		{
			DrawDebugLine(World, Evt.StartWorld, Evt.EndWorld, FColor(255, 226, 122), false, -1.0f, 0, 2.2f);
			break;
		}
		case ETcnDemoVfxKind::WallSpawn:
		{
			const FColor Col = (Evt.Team == ETcnDemoTeam::Blue) ? FColor(86, 216, 255) : FColor(255, 138, 80);
			const float Radius = static_cast<float>(28.0 * (1.0 + T * 1.8));
			DrawDebugCircle(World, Evt.StartWorld, Radius, 24, Col, false, -1.0f, 0, 2.5f, AxisX, AxisY, false);
			break;
		}
		case ETcnDemoVfxKind::KnockbackWave:
		{
			const FColor Col = (Evt.Team == ETcnDemoTeam::Blue) ? FColor(86, 216, 255) : FColor(255, 138, 61);
			const double CurRange = Evt.Range * (0.55 + T * 0.65);
			constexpr int32 Segs = 12;
			const double StartAng = Evt.FacingRad - UE_DOUBLE_PI / 3.0;
			const double StepAng = (UE_DOUBLE_TWO_PI / 3.0) / static_cast<double>(Segs);
			FVector PrevPt = Evt.StartWorld + FVector(FMath::Cos(StartAng) * CurRange, FMath::Sin(StartAng) * CurRange, 0.0);
			DrawDebugLine(World, Evt.StartWorld, PrevPt, Col, false, -1.0f, 0, 2.2f);
			for (int32 S = 1; S <= Segs; ++S)
			{
				const double Ang = StartAng + StepAng * static_cast<double>(S);
				const FVector NextPt = Evt.StartWorld + FVector(FMath::Cos(Ang) * CurRange, FMath::Sin(Ang) * CurRange, 0.0);
				DrawDebugLine(World, PrevPt, NextPt, Col, false, -1.0f, 0, 2.6f);
				PrevPt = NextPt;
			}
			DrawDebugLine(World, Evt.StartWorld, PrevPt, Col, false, -1.0f, 0, 2.2f);
			break;
		}
		case ETcnDemoVfxKind::MeleeLeap:
		{
			const FColor Col = (Evt.Team == ETcnDemoTeam::Blue) ? FColor(116, 242, 206) : FColor(255, 107, 214);
			const double Dist = FVector::Dist2D(Evt.StartWorld, Evt.EndWorld);
			const double ArcH = FMath::Min(180.0, 65.0 + Dist * 0.14);
			constexpr int32 Segs = 14;
			FVector PrevPt = Evt.StartWorld;
			for (int32 S = 1; S <= Segs; ++S)
			{
				const double Frac = static_cast<double>(S) / static_cast<double>(Segs);
				FVector Pt = FMath::Lerp(Evt.StartWorld, Evt.EndWorld, Frac);
				Pt.Z = Origin.Z + 22.0 + 4.0 * ArcH * Frac * (1.0 - Frac);
				DrawDebugLine(World, PrevPt, Pt, Col, false, -1.0f, 0, 2.5f);
				PrevPt = Pt;
			}
			break;
		}
		}
	}
#endif
}

void ATcnDemoArenaActor::DrawDebugOverlays() const
{
#if ENABLE_DRAW_DEBUG
	if (!DebugOptions.bShowPaths && !DebugOptions.bShowReviewAxis && !DebugOptions.bShowDynamicGrid && !DebugOptions.bShowSepVectors)
	{
		return;
	}

	UWorld* World = GetWorld();
	const UTcnNavSubsystem* NavSub = World ? World->GetSubsystem<UTcnNavSubsystem>() : nullptr;
	if (!NavSub)
	{
		return;
	}

	const FTcnNavWorld* NavWorld = NavSub->FindNavWorldNative(CombatRules.GetWorldHandle());
	if (!NavWorld)
	{
		return;
	}

	const FVector Origin = CombatRules.GetBoardOrigin();
	const FTcnPathMap& PathMap = NavWorld->GetPathMap();
	const double CellSize = PathMap.GetCellSize();
	const FVector TileExtent(CellSize * 0.45, CellSize * 0.45, 1.5);

	for (const FTcnUnitRecord& Unit : NavWorld->GetUnits())
	{
		if (!Unit.bActive)
		{
			continue;
		}

		const double WorldX = Origin.X + Unit.X;
		const double WorldY = Origin.Y + Unit.Y;
		const bool bBlue = (Unit.CooperationGroupId == 1u);

		// 1. 局部 A* 绕行路径
		if (DebugOptions.bShowPaths && Unit.LocalPath.Num() > 0 && Unit.LocalIdx < Unit.LocalPath.Num())
		{
			const FColor PathCol = Unit.bIsBypassing
				? FColor(255, 209, 71)
				: (bBlue ? FColor(79, 195, 255) : FColor(255, 123, 114));
			FVector Prev(WorldX, WorldY, Origin.Z + 5.0);
			for (int32 Idx = Unit.LocalIdx; Idx < Unit.LocalPath.Num(); ++Idx)
			{
				const FTcnWaypoint2D& Wp = Unit.LocalPath[Idx];
				const FVector Next(Origin.X + Wp.X, Origin.Y + Wp.Y, Origin.Z + 5.0);
				DrawDebugLine(World, Prev, Next, PathCol, false, -1.0f, 0, 2.0f);
				Prev = Next;
			}
		}

		// 2. 后退复核锁定主轴
		if (DebugOptions.bShowReviewAxis && Unit.RetreatReview.bActive)
		{
			FColor AxisCol(56, 232, 255);
			if (Unit.RetreatReview.Phase == ETcnRetreatReviewPhase::Allowed)
			{
				AxisCol = FColor(255, 112, 67);
			}
			else if (Unit.RetreatReview.Phase == ETcnRetreatReviewPhase::Extended)
			{
				AxisCol = FColor(179, 136, 255);
			}
			const FVector P1(WorldX, WorldY, Origin.Z + 18.0);
			const FVector P2(WorldX + Unit.RetreatReview.FwdX * 52.0, WorldY + Unit.RetreatReview.FwdY * 52.0, Origin.Z + 18.0);
			DrawDebugLine(World, P1, P2, AxisCol, false, -1.0f, 0, 2.6f);
		}

		// 3. 优先级分离力矢量
		if (DebugOptions.bShowSepVectors)
		{
			const double SepMag = FMath::Sqrt(Unit.SepX * Unit.SepX + Unit.SepY * Unit.SepY);
			if (SepMag >= 0.05)
			{
				const FVector P1(WorldX, WorldY, Origin.Z + 14.0);
				const FVector P2(WorldX + Unit.SepX * 12.0, WorldY + Unit.SepY * 12.0, Origin.Z + 14.0);
				DrawDebugLine(World, P1, P2, FColor(224, 64, 251), false, -1.0f, 0, 2.2f);
			}
		}

		// 4. 32-unit 动态占位细格
		if (DebugOptions.bShowDynamicGrid && Unit.FootprintId != INDEX_NONE)
		{
			if (const FTcnFootprint* Fp = PathMap.GetFootprint(Unit.FootprintId))
			{
				if (Fp->bInMap)
				{
					const FColor CellCol = Unit.bIsEngagedStationary
						? FColor(255, 184, 48)
						: (bBlue ? FColor(43, 130, 246) : FColor(232, 66, 63));
					for (int32 Gy = Fp->MinY; Gy <= Fp->MaxY; ++Gy)
					{
						for (int32 Gx = Fp->MinX; Gx <= Fp->MaxX; ++Gx)
						{
							const FVector Center(Origin.X + PathMap.GridToWorldX(Gx), Origin.Y + PathMap.GridToWorldY(Gy), Origin.Z + 2.0);
							DrawDebugBox(World, Center, TileExtent, CellCol, false, -1.0f, 0, 1.5f);
						}
					}
				}
			}
		}
	}
#endif
}

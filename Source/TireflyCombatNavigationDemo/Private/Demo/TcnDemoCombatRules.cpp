// Copyright Tirefly. All Rights Reserved.

#include "Demo/TcnDemoCombatRules.h"
#include "Demo/TcnDemoScenarioFactory.h"
#include "Subsystem/TcnNavSubsystem.h"
#include "Types/TcnConstants.h"

namespace
{
	constexpr double CombatWorldWidth = static_cast<double>(TcnConstants::DefaultGridWidth) * TcnConstants::DefaultCellSize;
	constexpr double CombatWorldHeight = static_cast<double>(TcnConstants::DefaultGridHeight) * TcnConstants::DefaultCellSize;

	double NormalizeAngleRad(double Angle)
	{
		while (Angle > UE_DOUBLE_PI)
		{
			Angle -= UE_DOUBLE_TWO_PI;
		}
		while (Angle < -UE_DOUBLE_PI)
		{
			Angle += UE_DOUBLE_TWO_PI;
		}
		return Angle;
	}

	double Dist2D(double Ax, double Ay, double Bx, double By)
	{
		const double Dx = Bx - Ax;
		const double Dy = By - Ay;
		return FMath::Sqrt(Dx * Dx + Dy * Dy);
	}

	int32 ComputeTier(double CollisionRadius)
	{
		const double Cells = CollisionRadius / TcnConstants::DefaultCellSize;
		if (Cells < 0.5)
		{
			return 0;
		}
		if (Cells < 1.0)
		{
			return 1;
		}
		if (Cells < 1.5)
		{
			return 2;
		}
		return 3;
	}

	void FillArchetypeFixedMeta(ETcnDemoArchetype Arch, FTcnDemoUnitState& OutUnit, FTcnUnitSpawnParams& OutSpawn)
	{
		switch (Arch)
		{
		case ETcnDemoArchetype::Tank:
			OutUnit.CollisionRadius = 48.0;
			OutUnit.Priority = 6;
			OutUnit.AcquireRange = FMath::Max(550.0, OutUnit.AttackRange + 180.0);
			OutUnit.bIsRanged = false;
			OutUnit.ProjectileSpeed = 0.0;
			OutSpawn.CollisionRadius = 48.0;
			OutSpawn.Priority = 6;
			OutSpawn.TurnRate = 0.5;
			OutSpawn.TurnTier = 5;
			OutSpawn.SepTier = 1;
			break;
		case ETcnDemoArchetype::Ranged:
			OutUnit.CollisionRadius = 32.0;
			OutUnit.Priority = 2;
			OutUnit.AcquireRange = FMath::Max(680.0, OutUnit.AttackRange + 180.0);
			OutUnit.bIsRanged = true;
			OutUnit.ProjectileSpeed = 980.0;
			OutSpawn.CollisionRadius = 32.0;
			OutSpawn.Priority = 2;
			OutSpawn.TurnRate = 0.6;
			OutSpawn.TurnTier = 0;
			OutSpawn.SepTier = 1;
			break;
		case ETcnDemoArchetype::Melee:
		default:
			OutUnit.CollisionRadius = 31.0;
			OutUnit.Priority = 3;
			OutUnit.AcquireRange = FMath::Max(600.0, OutUnit.AttackRange + 180.0);
			OutUnit.bIsRanged = false;
			OutUnit.ProjectileSpeed = 0.0;
			OutSpawn.CollisionRadius = 31.0;
			OutSpawn.Priority = 3;
			OutSpawn.TurnRate = 0.6;
			OutSpawn.TurnTier = 6;
			OutSpawn.SepTier = 2;
			break;
		}
		OutUnit.Tier = ComputeTier(OutUnit.CollisionRadius);
	}
}

FTcnDemoCombatRules::FTcnDemoCombatRules()
{
	BlueTeamStats = FTcnDemoTeamStats::MakeDefaults();
	RedTeamStats = FTcnDemoTeamStats::MakeDefaults();
}

void FTcnDemoCombatRules::Initialize(UTcnNavSubsystem* InSubsystem, const FVector& InBoardOrigin)
{
	NavSubsystem = InSubsystem;
	BoardOrigin = InBoardOrigin;
	BlueTeamStats = FTcnDemoTeamStats::MakeDefaults();
	RedTeamStats = FTcnDemoTeamStats::MakeDefaults();
	Tuning = FTcnNavTuningParams();
}

void FTcnDemoCombatRules::Shutdown()
{
	if (UTcnNavSubsystem* Sub = NavSubsystem.Get())
	{
		if (WorldHandle.IsValid())
		{
			Sub->DestroyNavWorld(WorldHandle);
		}
	}
	WorldHandle = FTcnNavWorldHandle();
	Units.Empty();
	Projectiles.Empty();
	WallVisuals.Empty();
	VfxEvents.Empty();
}

void FTcnDemoCombatRules::RebuildNavWorld()
{
	UTcnNavSubsystem* Sub = NavSubsystem.Get();
	if (!Sub)
	{
		return;
	}

	if (WorldHandle.IsValid())
	{
		Sub->DestroyNavWorld(WorldHandle);
		WorldHandle = FTcnNavWorldHandle();
	}

	FTcnWorldInitParams InitParams;
	InitParams.Config.CellSize = TcnConstants::DefaultCellSize;
	InitParams.Config.GridWidth = TcnConstants::DefaultGridWidth;
	InitParams.Config.GridHeight = TcnConstants::DefaultGridHeight;
	InitParams.Config.BoardOriginZ = BoardOrigin.Z;
	InitParams.Config.RngSeed = static_cast<int32>(TcnConstants::DefaultRngSeed);
	InitParams.Config.Tuning = Tuning;
	InitParams.BoardOrigin = BoardOrigin;
	InitParams.bUseRecastNavMesh = false;

	WorldHandle = Sub->CreateNavWorld(InitParams);
	Sub->SetNavWorldAutoTick(WorldHandle, false);

	for (const FTcnDemoObstacleRect& Obs : StaticObstacles)
	{
		Sub->AddStaticObstacleRect(WorldHandle, Obs.MinX, Obs.MinY, Obs.MaxX, Obs.MaxY);
	}

	Units.Empty();
	Projectiles.Empty();
	WallVisuals.Empty();
	VfxEvents.Empty();
	Metrics = FTcnDemoMetrics();
	Rng.Reset(20261203u);
	NextUnitId = 1;
	bHasWinner = false;
	bIsDraw = false;
}

FTcnUnitSpawnParams FTcnDemoCombatRules::MakeNavSpawnParams(
	ETcnDemoTeam Team,
	ETcnDemoArchetype Archetype,
	const FVector2D& WorldPos,
	const FTcnDemoUnitStats& Stats) const
{
	FTcnUnitSpawnParams Spawn;
	Spawn.X = WorldPos.X;
	Spawn.Y = WorldPos.Y;
	Spawn.Facing = (Team == ETcnDemoTeam::Blue) ? 0.0 : UE_DOUBLE_PI;
	Spawn.MoveSpeed = Stats.MoveSpeed;
	Spawn.EngageRange = Stats.AttackRange;
	Spawn.CooperationGroupId = (Team == ETcnDemoTeam::Blue) ? 1 : 2;
	Spawn.bHoldPosition = false;
	return Spawn;
}

void FTcnDemoCombatRules::LoadScenario(ETcnDemoScenarioId ScenarioId, bool bKeepTeamStats)
{
	CurrentScenarioId = ScenarioId;
	if (!bKeepTeamStats)
	{
		BlueTeamStats = FTcnDemoTeamStats::MakeDefaults();
		RedTeamStats = FTcnDemoTeamStats::MakeDefaults();
	}

	const FTcnDemoScenarioDef Scenario = FTcnDemoScenarioFactory::BuildScenario(ScenarioId);
	StaticObstacles = Scenario.Obstacles;
	RebuildNavWorld();

	for (const FTcnDemoUnitSpawnSpec& Spec : Scenario.Units)
	{
		const FVector2D WorldPos(BoardOrigin.X + Spec.LocalX, BoardOrigin.Y + Spec.LocalY);
		SpawnUnitAtWorld(Spec.Team, Spec.Archetype, WorldPos, false);
	}

	SaveCurrentLayout();
	SimMode = ETcnDemoSimMode::Setup;
}

void FTcnDemoCombatRules::SaveCurrentLayout()
{
	SavedLayout.Obstacles = StaticObstacles;
	SavedLayout.Units.Empty();

	UTcnNavSubsystem* Sub = NavSubsystem.Get();
	for (const FTcnDemoUnitState& Unit : Units)
	{
		if (!Unit.bAlive)
		{
			continue;
		}
		FTcnUnitNavSnapshot Snap;
		if (Sub && Sub->TryGetUnitSnapshot(WorldHandle, Unit.NavHandle, Snap))
		{
			SavedLayout.Units.Add({
				Unit.Team,
				Unit.Archetype,
				Snap.X - BoardOrigin.X,
				Snap.Y - BoardOrigin.Y
			});
		}
	}
	SavedLayout.bValid = true;
}

void FTcnDemoCombatRules::StartTest()
{
	if (SimMode == ETcnDemoSimMode::Paused)
	{
		ResumeTest();
		return;
	}

	if (SimMode == ETcnDemoSimMode::Setup)
	{
		SaveCurrentLayout();
	}

	SimMode = ETcnDemoSimMode::Running;
	bHasWinner = false;
	bIsDraw = false;

	UTcnNavSubsystem* Sub = NavSubsystem.Get();
	if (!Sub)
	{
		return;
	}

	TArray<int32> BlueIds;
	TArray<int32> RedIds;
	double BlueSumX = 0.0;
	double BlueSumY = 0.0;
	double RedSumX = 0.0;
	double RedSumY = 0.0;

	for (const FTcnDemoUnitState& Unit : Units)
	{
		if (!Unit.bAlive)
		{
			continue;
		}
		FTcnUnitNavSnapshot Snap;
		if (!Sub->TryGetUnitSnapshot(WorldHandle, Unit.NavHandle, Snap))
		{
			continue;
		}
		if (Unit.Team == ETcnDemoTeam::Blue)
		{
			BlueIds.Add(Unit.UnitId);
			BlueSumX += Snap.X;
			BlueSumY += Snap.Y;
		}
		else
		{
			RedIds.Add(Unit.UnitId);
			RedSumX += Snap.X;
			RedSumY += Snap.Y;
		}
	}

	if (BlueIds.Num() > 0 && RedIds.Num() > 0)
	{
		const FVector2D RedCenter(RedSumX / static_cast<double>(RedIds.Num()), RedSumY / static_cast<double>(RedIds.Num()));
		const FVector2D BlueCenter(BlueSumX / static_cast<double>(BlueIds.Num()), BlueSumY / static_cast<double>(BlueIds.Num()));
		IssueGroupOrder(BlueIds, ETcnDemoUnitOrder::AttackMove, RedCenter, INDEX_NONE);
		IssueGroupOrder(RedIds, ETcnDemoUnitOrder::AttackMove, BlueCenter, INDEX_NONE);
	}
}

void FTcnDemoCombatRules::PauseTest()
{
	if (SimMode == ETcnDemoSimMode::Running)
	{
		SimMode = ETcnDemoSimMode::Paused;
	}
}

void FTcnDemoCombatRules::ResumeTest()
{
	if (SimMode == ETcnDemoSimMode::Paused)
	{
		SimMode = ETcnDemoSimMode::Running;
	}
}

void FTcnDemoCombatRules::ResetTest()
{
	if (!SavedLayout.bValid)
	{
		LoadScenario(CurrentScenarioId, true);
		return;
	}

	StaticObstacles = SavedLayout.Obstacles;
	RebuildNavWorld();

	for (const FTcnDemoUnitSpawnSpec& Spec : SavedLayout.Units)
	{
		const FVector2D WorldPos(BoardOrigin.X + Spec.LocalX, BoardOrigin.Y + Spec.LocalY);
		SpawnUnitAtWorld(Spec.Team, Spec.Archetype, WorldPos, false);
	}

	SimMode = ETcnDemoSimMode::Setup;
}

int32 FTcnDemoCombatRules::SpawnUnitAtWorld(
	ETcnDemoTeam Team,
	ETcnDemoArchetype Archetype,
	const FVector2D& WorldPos,
	bool bSelectOnlyNew)
{
	UTcnNavSubsystem* Sub = NavSubsystem.Get();
	if (!Sub || !WorldHandle.IsValid())
	{
		return INDEX_NONE;
	}

	const FVector2D ClampedWorld(
		FMath::Clamp(WorldPos.X, BoardOrigin.X + 64.0, BoardOrigin.X + CombatWorldWidth - 64.0),
		FMath::Clamp(WorldPos.Y, BoardOrigin.Y + 64.0, BoardOrigin.Y + CombatWorldHeight - 64.0));

	const FTcnDemoUnitStats& Stats = GetTeamStats(Team).GetStats(Archetype);
	FTcnUnitSpawnParams SpawnParams = MakeNavSpawnParams(Team, Archetype, ClampedWorld, Stats);

	FTcnDemoUnitState NewUnit;
	NewUnit.UnitId = NextUnitId++;
	NewUnit.Team = Team;
	NewUnit.Archetype = Archetype;
	NewUnit.MaxHp = FMath::Max(1.0, Stats.MaxHp);
	NewUnit.Hp = NewUnit.MaxHp;
	NewUnit.MaxMana = 100.0;
	NewUnit.Mana = 0.0;
	NewUnit.Damage = Stats.Damage;
	NewUnit.AttackSpeed = Stats.AttackSpeed;
	NewUnit.MoveSpeed = Stats.MoveSpeed;
	NewUnit.AttackRange = Stats.AttackRange;
	FillArchetypeFixedMeta(Archetype, NewUnit, SpawnParams);

	NewUnit.NavHandle = Sub->RegisterUnit(WorldHandle, SpawnParams);
	if (!NewUnit.NavHandle.IsValid())
	{
		return INDEX_NONE;
	}

	if (bSelectOnlyNew)
	{
		ClearSelection();
		NewUnit.bSelected = true;
	}

	const int32 OutId = NewUnit.UnitId;
	Units.Add(MoveTemp(NewUnit));
	return OutId;
}

int32 FTcnDemoCombatRules::SpawnUnitDefaultPosition(ETcnDemoTeam Team, ETcnDemoArchetype Archetype)
{
	const double LocalX = (Team == ETcnDemoTeam::Blue ? 900.0 : 1660.0) + (Rng.NextFloat01() - 0.5) * 140.0;
	const double LocalY = 1024.0 + (Rng.NextFloat01() - 0.5) * 260.0;
	const int32 NewId = SpawnUnitAtWorld(Team, Archetype, FVector2D(BoardOrigin.X + LocalX, BoardOrigin.Y + LocalY), true);
	if (SimMode == ETcnDemoSimMode::Setup && NewId != INDEX_NONE)
	{
		SaveCurrentLayout();
	}
	return NewId;
}

void FTcnDemoCombatRules::DeleteSelectedUnits()
{
	UTcnNavSubsystem* Sub = NavSubsystem.Get();
	bool bDeletedAny = false;
	for (int32 Idx = Units.Num() - 1; Idx >= 0; --Idx)
	{
		if (Units[Idx].bAlive && Units[Idx].bSelected)
		{
			if (Sub && Units[Idx].NavHandle.IsValid())
			{
				Sub->UnregisterUnit(WorldHandle, Units[Idx].NavHandle);
			}
			Units.RemoveAt(Idx);
			bDeletedAny = true;
		}
	}

	if (bDeletedAny && SimMode == ETcnDemoSimMode::Setup)
	{
		SaveCurrentLayout();
	}
}

void FTcnDemoCombatRules::ClearSelection()
{
	for (FTcnDemoUnitState& Unit : Units)
	{
		Unit.bSelected = false;
	}
}

void FTcnDemoCombatRules::SetUnitSelected(int32 UnitId, bool bSelected)
{
	if (FTcnDemoUnitState* Unit = FindUnitById(UnitId))
	{
		Unit->bSelected = bSelected && Unit->bAlive;
	}
}

void FTcnDemoCombatRules::SelectSameTeamAndArchetype(int32 ReferenceUnitId)
{
	const FTcnDemoUnitState* Ref = FindUnitById(ReferenceUnitId);
	if (!Ref || !Ref->bAlive)
	{
		return;
	}
	const ETcnDemoTeam Team = Ref->Team;
	const ETcnDemoArchetype Arch = Ref->Archetype;
	for (FTcnDemoUnitState& Unit : Units)
	{
		if (Unit.bAlive && Unit.Team == Team && Unit.Archetype == Arch)
		{
			Unit.bSelected = true;
		}
	}
}

void FTcnDemoCombatRules::IssueGroupOrder(
	const TArray<int32>& SelectedUnitIds,
	ETcnDemoUnitOrder OrderType,
	const FVector2D& TargetWorldPos,
	int32 TargetUnitId)
{
	UTcnNavSubsystem* Sub = NavSubsystem.Get();
	if (!Sub || !WorldHandle.IsValid() || SelectedUnitIds.Num() == 0)
	{
		return;
	}

	TArray<FTcnDemoUnitState*> AliveUnits;
	TArray<FVector2D> CurrentPositions;
	double SumX = 0.0;
	double SumY = 0.0;
	for (int32 UnitId : SelectedUnitIds)
	{
		FTcnDemoUnitState* Unit = FindUnitById(UnitId);
		if (!Unit || !Unit->bAlive)
		{
			continue;
		}
		FTcnUnitNavSnapshot Snap;
		if (!Sub->TryGetUnitSnapshot(WorldHandle, Unit->NavHandle, Snap))
		{
			continue;
		}
		AliveUnits.Add(Unit);
		CurrentPositions.Add(FVector2D(Snap.X, Snap.Y));
		SumX += Snap.X;
		SumY += Snap.Y;
	}

	if (AliveUnits.Num() == 0)
	{
		return;
	}

	const FVector2D Centroid(SumX / static_cast<double>(AliveUnits.Num()), SumY / static_cast<double>(AliveUnits.Num()));

	// 布阵态右键：保持相对阵型偏移直接瞬移并保存快照
	if (SimMode == ETcnDemoSimMode::Setup && (OrderType == ETcnDemoUnitOrder::Move || OrderType == ETcnDemoUnitOrder::AttackMove))
	{
		for (int32 Idx = 0; Idx < AliveUnits.Num(); ++Idx)
		{
			FTcnDemoUnitState* Unit = AliveUnits[Idx];
			const FVector2D Offset = CurrentPositions[Idx] - Centroid;
			const FVector2D NewPos(
				FMath::Clamp(TargetWorldPos.X + Offset.X, BoardOrigin.X + 64.0, BoardOrigin.X + CombatWorldWidth - 64.0),
				FMath::Clamp(TargetWorldPos.Y + Offset.Y, BoardOrigin.Y + 64.0, BoardOrigin.Y + CombatWorldHeight - 64.0));

			Sub->UnregisterUnit(WorldHandle, Unit->NavHandle);
			const FTcnDemoUnitStats& Stats = GetTeamStats(Unit->Team).GetStats(Unit->Archetype);
			FTcnUnitSpawnParams SpawnParams = MakeNavSpawnParams(Unit->Team, Unit->Archetype, NewPos, Stats);
			FillArchetypeFixedMeta(Unit->Archetype, *Unit, SpawnParams);
			Unit->NavHandle = Sub->RegisterUnit(WorldHandle, SpawnParams);
		}
		SaveCurrentLayout();

		FTcnDemoVfxEvent Evt;
		Evt.Kind = ETcnDemoVfxKind::MoveOrder;
		Evt.StartWorld = FVector(TargetWorldPos.X, TargetWorldPos.Y, BoardOrigin.Z + 3.0);
		Evt.MaxAge = 0.45;
		EmitVfx(Evt);
		return;
	}

	if (OrderType == ETcnDemoUnitOrder::Stop || OrderType == ETcnDemoUnitOrder::Hold)
	{
		const bool bHold = (OrderType == ETcnDemoUnitOrder::Hold);
		for (FTcnDemoUnitState* Unit : AliveUnits)
		{
			Unit->OrderType = OrderType;
			Unit->TargetUnitId = INDEX_NONE;
			Unit->LastEvent = bHold ? TEXT("原地停驻 (Hold)") : TEXT("停止 (Stop)");
			Sub->ClearUnitOrder(WorldHandle, Unit->NavHandle);
			FTcnUnitDynamicStats DynStats;
			DynStats.bUpdateHoldPosition = true;
			DynStats.bHoldPosition = bHold;
			Sub->UpdateUnitDynamicStats(WorldHandle, Unit->NavHandle, DynStats);
		}
		return;
	}

	// 取消原有 Hold 状态
	for (FTcnDemoUnitState* Unit : AliveUnits)
	{
		FTcnUnitDynamicStats DynStats;
		DynStats.bUpdateHoldPosition = true;
		DynStats.bHoldPosition = false;
		Sub->UpdateUnitDynamicStats(WorldHandle, Unit->NavHandle, DynStats);
	}

	if (OrderType == ETcnDemoUnitOrder::AttackTarget)
	{
		FTcnDemoUnitState* TargetUnit = FindUnitById(TargetUnitId);
		if (TargetUnit && TargetUnit->bAlive)
		{
			FTcnUnitNavSnapshot TargetSnap;
			Sub->TryGetUnitSnapshot(WorldHandle, TargetUnit->NavHandle, TargetSnap);
			for (FTcnDemoUnitState* Unit : AliveUnits)
			{
				Unit->OrderType = ETcnDemoUnitOrder::AttackTarget;
				Unit->TargetUnitId = TargetUnit->UnitId;
				Unit->OrderGoalX = TargetSnap.X;
				Unit->OrderGoalY = TargetSnap.Y;
				Unit->LastEvent = FString::Printf(TEXT("集火 #%d"), TargetUnit->UnitId);
				Sub->SetUnitTarget(WorldHandle, Unit->NavHandle, TargetUnit->NavHandle);
			}

			FTcnDemoVfxEvent Evt;
			Evt.Kind = ETcnDemoVfxKind::AttackOrder;
			Evt.StartWorld = FVector(TargetSnap.X, TargetSnap.Y, BoardOrigin.Z + 3.0);
			Evt.MaxAge = 0.45;
			EmitVfx(Evt);
			return;
		}
	}

	TArray<FTcnUnitHandle> GroupHandles;
	GroupHandles.Reserve(AliveUnits.Num());
	for (FTcnDemoUnitState* Unit : AliveUnits)
	{
		Unit->OrderType = OrderType;
		if (OrderType == ETcnDemoUnitOrder::Move)
		{
			Unit->TargetUnitId = INDEX_NONE;
			Unit->LastEvent = TEXT("右键移动");
		}
		else
		{
			Unit->LastEvent = TEXT("A 键攻击移动");
		}
		Unit->OrderGoalX = TargetWorldPos.X;
		Unit->OrderGoalY = TargetWorldPos.Y;
		GroupHandles.Add(Unit->NavHandle);
	}

	FTcnGroupOrderParams GroupParams;
	GroupParams.Units = MoveTemp(GroupHandles);
	GroupParams.GoalX = FMath::Clamp(TargetWorldPos.X, BoardOrigin.X + 64.0, BoardOrigin.X + CombatWorldWidth - 64.0);
	GroupParams.GoalY = FMath::Clamp(TargetWorldPos.Y, BoardOrigin.Y + 64.0, BoardOrigin.Y + CombatWorldHeight - 64.0);
	GroupParams.bPrewriteInitialVelocity = true;
	Sub->IssueGroupOrder(WorldHandle, GroupParams);

	FTcnDemoVfxEvent Evt;
	Evt.Kind = (OrderType == ETcnDemoUnitOrder::Move) ? ETcnDemoVfxKind::MoveOrder : ETcnDemoVfxKind::AttackOrder;
	Evt.StartWorld = FVector(GroupParams.GoalX, GroupParams.GoalY, BoardOrigin.Z + 3.0);
	Evt.MaxAge = 0.45;
	EmitVfx(Evt);
}

void FTcnDemoCombatRules::ApplyTuning(const FTcnNavTuningParams& NewTuning)
{
	Tuning = NewTuning;
	Tuning.MinWait = FMath::Clamp(Tuning.MinWait, 0.0, 5.0);
	Tuning.MaxWait = FMath::Clamp(FMath::Max(Tuning.MinWait, Tuning.MaxWait), 0.0, 6.0);
	Tuning.BypassLockFrames = FMath::Clamp(Tuning.BypassLockFrames, 0, 90);
	Tuning.BackPenalty = FMath::Clamp(Tuning.BackPenalty, 0, 40);
	Tuning.RevisitPenalty = FMath::Clamp(Tuning.RevisitPenalty, 0, 20);
	Tuning.PathSwitchMargin = FMath::Clamp(Tuning.PathSwitchMargin, 0.0, 2.0);

	if (UTcnNavSubsystem* Sub = NavSubsystem.Get())
	{
		if (WorldHandle.IsValid())
		{
			Sub->ApplyTuningOverride(WorldHandle, Tuning);
		}
	}
}

void FTcnDemoCombatRules::RestoreDefaultTuning()
{
	ApplyTuning(FTcnNavTuningParams());
}

void FTcnDemoCombatRules::ApplyPureWc3Tuning()
{
	FTcnNavTuningParams Wc3 = Tuning;
	Wc3.MinWait = 0.0;
	Wc3.MaxWait = 0.0;
	Wc3.BackPenalty = 6;
	Wc3.RevisitPenalty = 0;
	Wc3.PathSwitchMargin = 0.0;
	ApplyTuning(Wc3);
}

void FTcnDemoCombatRules::UpdateTeamUnitStats(ETcnDemoTeam Team, ETcnDemoArchetype Archetype, const FTcnDemoUnitStats& NewStats)
{
	FTcnDemoTeamStats& TeamStatsRef = (Team == ETcnDemoTeam::Blue) ? BlueTeamStats : RedTeamStats;
	FTcnDemoUnitStats& TargetStats = TeamStatsRef.GetStats(Archetype);
	TargetStats.MaxHp = FMath::Clamp(NewStats.MaxHp, 1.0, 3000.0);
	TargetStats.Damage = FMath::Clamp(NewStats.Damage, 0.0, 300.0);
	TargetStats.AttackSpeed = FMath::Clamp(NewStats.AttackSpeed, 0.0, 5.0);
	TargetStats.MoveSpeed = FMath::Clamp(NewStats.MoveSpeed, 0.0, 520.0);
	TargetStats.AttackRange = FMath::Clamp(NewStats.AttackRange, 30.0, 1200.0);

	UTcnNavSubsystem* Sub = NavSubsystem.Get();
	for (FTcnDemoUnitState& Unit : Units)
	{
		if (!Unit.bAlive || Unit.Team != Team || Unit.Archetype != Archetype)
		{
			continue;
		}
		const double HpRatio = (Unit.MaxHp > 0.0) ? (Unit.Hp / Unit.MaxHp) : 1.0;
		Unit.MaxHp = TargetStats.MaxHp;
		Unit.Hp = (SimMode == ETcnDemoSimMode::Setup)
			? Unit.MaxHp
			: FMath::Clamp(Unit.MaxHp * HpRatio, 1.0, Unit.MaxHp);
		Unit.Damage = TargetStats.Damage;
		Unit.AttackSpeed = TargetStats.AttackSpeed;
		Unit.MoveSpeed = TargetStats.MoveSpeed;
		Unit.AttackRange = TargetStats.AttackRange;

		const double BaseAcquire = (Archetype == ETcnDemoArchetype::Tank) ? 550.0 : ((Archetype == ETcnDemoArchetype::Ranged) ? 680.0 : 600.0);
		Unit.AcquireRange = FMath::Max(BaseAcquire, Unit.AttackRange + 180.0);

		if (Sub && WorldHandle.IsValid())
		{
			FTcnUnitDynamicStats Dyn;
			Dyn.MoveSpeed = Unit.MoveSpeed;
			Dyn.EngageRange = Unit.AttackRange;
			Sub->UpdateUnitDynamicStats(WorldHandle, Unit.NavHandle, Dyn);
		}
	}
}

void FTcnDemoCombatRules::StepLogicFrame()
{
	if (SimMode != ETcnDemoSimMode::Running && SimMode != ETcnDemoSimMode::Paused)
	{
		return;
	}

	UTcnNavSubsystem* Sub = NavSubsystem.Get();
	if (!Sub || !WorldHandle.IsValid())
	{
		return;
	}

	// 1. 推进 1 帧 30Hz 导航内核
	Sub->StepNavWorldFixedFrame(WorldHandle);
	UpdateWallVisuals();

	// 2. 收集存活单位并做确定性洗牌
	TArray<int32> ActiveIndices;
	ActiveIndices.Reserve(Units.Num());
	for (int32 Idx = 0; Idx < Units.Num(); ++Idx)
	{
		if (Units[Idx].bAlive)
		{
			ActiveIndices.Add(Idx);
		}
	}
	for (int32 Idx = ActiveIndices.Num() - 1; Idx > 0; --Idx)
	{
		const int32 SwapIdx = Rng.NextInt(Idx + 1);
		ActiveIndices.Swap(Idx, SwapIdx);
	}

	TArray<FTcnUnitHandle> CandidateScratch;
	CandidateScratch.Reserve(Units.Num());

	// 3. 战斗、索敌仲裁与满蓝技能释放
	for (int32 UnitIdx : ActiveIndices)
	{
		FTcnDemoUnitState& Unit = Units[UnitIdx];
		if (!Unit.bAlive)
		{
			continue;
		}

		if (Unit.AttackCooldown > 0.0)
		{
			Unit.AttackCooldown = FMath::Max(0.0, Unit.AttackCooldown - TcnConstants::LogicDt);
		}
		if (Unit.AttackAnimTimer > 0.0)
		{
			Unit.AttackAnimTimer = FMath::Max(0.0, Unit.AttackAnimTimer - TcnConstants::LogicDt);
		}
		if (Unit.HitFlashTimer > 0.0)
		{
			Unit.HitFlashTimer = FMath::Max(0.0, Unit.HitFlashTimer - TcnConstants::LogicDt);
		}

		FTcnUnitNavSnapshot SelfSnap;
		if (!Sub->TryGetUnitSnapshot(WorldHandle, Unit.NavHandle, SelfSnap))
		{
			continue;
		}

		Unit.bIsAttackingStationary = false;

		if (SelfSnap.bInForcedMotion)
		{
			continue;
		}

		// 跳背落地后立刻锁定目标
		if (Unit.PendingLeapTargetId != INDEX_NONE)
		{
			FTcnDemoUnitState* LeapTarget = FindUnitById(Unit.PendingLeapTargetId);
			Unit.PendingLeapTargetId = INDEX_NONE;
			if (LeapTarget && LeapTarget->bAlive)
			{
				Unit.TargetUnitId = LeapTarget->UnitId;
				Unit.OrderType = ETcnDemoUnitOrder::AttackTarget;
				Sub->SetUnitTarget(WorldHandle, Unit.NavHandle, LeapTarget->NavHandle);
				Unit.LastEvent = FString::Printf(TEXT("跳背落地·锁定 #%d"), LeapTarget->UnitId);
			}
		}

		// 满 100 蓝释技
		if (Unit.Mana >= Unit.MaxMana && TryCastSkill(Unit, SelfSnap))
		{
			continue;
		}

		// 清理已死亡目标
		FTcnDemoUnitState* CurrentTarget = FindUnitById(Unit.TargetUnitId);
		if (CurrentTarget && !CurrentTarget->bAlive)
		{
			Unit.TargetUnitId = INDEX_NONE;
			CurrentTarget = nullptr;
			if (Unit.OrderType == ETcnDemoUnitOrder::AttackTarget)
			{
				Unit.OrderType = ETcnDemoUnitOrder::AttackMove;
			}
		}

		// 非纯 Move/Stop 指令时执行策略反转索敌仲裁
		if (Unit.OrderType != ETcnDemoUnitOrder::Move && Unit.OrderType != ETcnDemoUnitOrder::Stop)
		{
			CandidateScratch.Reset();
			const double SearchRange = (Unit.OrderType == ETcnDemoUnitOrder::Hold)
				? (Unit.AttackRange + 40.0)
				: FMath::Max(Unit.AcquireRange, 2600.0);

			for (const FTcnDemoUnitState& Other : Units)
			{
				if (!Other.bAlive || Other.Team == Unit.Team)
				{
					continue;
				}
				FTcnUnitNavSnapshot OtherSnap;
				if (!Sub->TryGetUnitSnapshot(WorldHandle, Other.NavHandle, OtherSnap))
				{
					continue;
				}
				if (Dist2D(SelfSnap.X, SelfSnap.Y, OtherSnap.X, OtherSnap.Y) <= SearchRange)
				{
					CandidateScratch.Add(Other.NavHandle);
				}
			}

			if (CandidateScratch.Num() > 0)
			{
				FTcnRetargetRequest Req;
				Req.SelfHandle = Unit.NavHandle;
				Req.CandidateHandles = CandidateScratch;
				Req.EngageRange = Unit.AttackRange;
				Req.AcquireRange = SearchRange;

				const FTcnRetargetResult Res = Sub->EvaluateRetargetCandidates(WorldHandle, Req);
				if (Res.SelectedHandle.IsValid())
				{
					if (FTcnDemoUnitState* Selected = FindUnitByHandle(Res.SelectedHandle))
					{
						if (Res.bChanged || Unit.TargetUnitId != Selected->UnitId)
						{
							Unit.TargetUnitId = Selected->UnitId;
							Sub->SetUnitTarget(WorldHandle, Unit.NavHandle, Selected->NavHandle);
						}
						CurrentTarget = Selected;
					}
				}
				else if (!CurrentTarget)
				{
					// 兜底挑最近敌方（与 WebDemo findBestEnemy 一致）
					FTcnDemoUnitState* BestEnemy = nullptr;
					double BestScore = TNumericLimits<double>::Max();
					for (FTcnDemoUnitState& Other : Units)
					{
						if (!Other.bAlive || Other.Team == Unit.Team)
						{
							continue;
						}
						FTcnUnitNavSnapshot OtherSnap;
						if (!Sub->TryGetUnitSnapshot(WorldHandle, Other.NavHandle, OtherSnap))
						{
							continue;
						}
						const double Dist = Dist2D(SelfSnap.X, SelfSnap.Y, OtherSnap.X, OtherSnap.Y);
						if (Dist > SearchRange)
						{
							continue;
						}
						const double Score = Dist - (Other.Archetype == ETcnDemoArchetype::Tank ? 12.0 : 0.0);
						if (Score < BestScore)
						{
							BestScore = Score;
							BestEnemy = &Other;
						}
					}
					if (BestEnemy)
					{
						Unit.TargetUnitId = BestEnemy->UnitId;
						Sub->SetUnitTarget(WorldHandle, Unit.NavHandle, BestEnemy->NavHandle);
						CurrentTarget = BestEnemy;
					}
				}
			}
		}

		// 边缘射程内普攻判定
		if (CurrentTarget && CurrentTarget->bAlive)
		{
			FTcnUnitNavSnapshot TargetSnap;
			if (Sub->TryGetUnitSnapshot(WorldHandle, CurrentTarget->NavHandle, TargetSnap))
			{
				const double EdgeDist = Dist2D(SelfSnap.X, SelfSnap.Y, TargetSnap.X, TargetSnap.Y) - (Unit.CollisionRadius + CurrentTarget->CollisionRadius) * 0.5;
				if (EdgeDist <= Unit.AttackRange)
				{
					Unit.bIsAttackingStationary = true;
					Unit.LastEvent = TEXT("站桩攻击 (speed=0)");
					if (Unit.AttackSpeed > 0.0 && Unit.AttackCooldown <= 0.0)
					{
						const double DesiredFacing = FMath::Atan2(TargetSnap.Y - SelfSnap.Y, TargetSnap.X - SelfSnap.X);
						const double AngleDiff = FMath::Abs(NormalizeAngleRad(DesiredFacing - SelfSnap.Facing));
						if (AngleDiff <= 0.65)
						{
							PerformAttack(Unit, SelfSnap, *CurrentTarget, TargetSnap);
						}
					}
				}
			}
		}
	}

	// 4. 更新弹道
	UpdateProjectiles();

	// 5. 胜负判定
	int32 BlueAlive = 0;
	int32 RedAlive = 0;
	GetAliveCounts(BlueAlive, RedAlive);
	if (BlueAlive == 0 || RedAlive == 0)
	{
		SimMode = ETcnDemoSimMode::Finished;
		bHasWinner = true;
		if (BlueAlive > 0)
		{
			bIsDraw = false;
			WinnerTeam = ETcnDemoTeam::Blue;
		}
		else if (RedAlive > 0)
		{
			bIsDraw = false;
			WinnerTeam = ETcnDemoTeam::Red;
		}
		else
		{
			bIsDraw = true;
		}
	}
}

bool FTcnDemoCombatRules::TryCastSkill(FTcnDemoUnitState& Unit, const FTcnUnitNavSnapshot& SelfSnap)
{
	UTcnNavSubsystem* Sub = NavSubsystem.Get();
	if (!Sub)
	{
		return false;
	}

	// 1. 远程输出：正前方 50% 射程处筑 200x50 动态能量墙，持续 8s
	if (Unit.Archetype == ETcnDemoArchetype::Ranged)
	{
		FTcnDemoUnitState* Target = FindUnitById(Unit.TargetUnitId);
		if (!Target || !Target->bAlive)
		{
			double BestDist = TNumericLimits<double>::Max();
			for (FTcnDemoUnitState& Other : Units)
			{
				if (!Other.bAlive || Other.Team == Unit.Team)
				{
					continue;
				}
				FTcnUnitNavSnapshot OtherSnap;
				if (Sub->TryGetUnitSnapshot(WorldHandle, Other.NavHandle, OtherSnap))
				{
					const double D = Dist2D(SelfSnap.X, SelfSnap.Y, OtherSnap.X, OtherSnap.Y);
					if (D < BestDist)
					{
						BestDist = D;
						Target = &Other;
					}
				}
			}
		}
		if (!Target)
		{
			return false;
		}

		FTcnUnitNavSnapshot TargetSnap;
		if (!Sub->TryGetUnitSnapshot(WorldHandle, Target->NavHandle, TargetSnap))
		{
			return false;
		}

		const double NormalAngle = FMath::Atan2(TargetSnap.Y - SelfSnap.Y, TargetSnap.X - SelfSnap.X);
		const double DistAhead = Unit.AttackRange * 0.5;
		const double WallX = FMath::Clamp(SelfSnap.X + FMath::Cos(NormalAngle) * DistAhead, BoardOrigin.X + 96.0, BoardOrigin.X + CombatWorldWidth - 96.0);
		const double WallY = FMath::Clamp(SelfSnap.Y + FMath::Sin(NormalAngle) * DistAhead, BoardOrigin.Y + 96.0, BoardOrigin.Y + CombatWorldHeight - 96.0);

		FTcnDynamicWallParams WallParams;
		WallParams.CenterX = WallX;
		WallParams.CenterY = WallY;
		WallParams.NormalX = FMath::Cos(NormalAngle);
		WallParams.NormalY = FMath::Sin(NormalAngle);
		WallParams.HalfLength = 100.0;
		WallParams.HalfThickness = 25.0;
		WallParams.Duration = 8.0;
		WallParams.CooperationGroupId = (Unit.Team == ETcnDemoTeam::Blue) ? 1 : 2;

		const FTcnDynamicWallHandle WallHandle = Sub->AddDynamicWall(WorldHandle, WallParams);
		if (!WallHandle.IsValid())
		{
			return false;
		}

		Unit.Mana = 0.0;
		Unit.SkillCastCount++;
		Unit.AttackAnimTimer = 0.24;
		Unit.LastEvent = TEXT("筑起能量墙 (8s)");
		Metrics.RangedWalls++;

		FTcnDemoWallVisual Vis;
		Vis.Handle = WallHandle;
		Vis.Team = Unit.Team;
		Vis.WorldCenter = FVector(WallX, WallY, BoardOrigin.Z);
		Vis.NormalAngleRad = NormalAngle;
		Vis.Length = 200.0;
		Vis.Thickness = 50.0;
		Vis.Duration = 8.0;
		Vis.Remaining = 8.0;
		WallVisuals.Add(Vis);

		FTcnDemoVfxEvent Evt;
		Evt.Kind = ETcnDemoVfxKind::WallSpawn;
		Evt.Team = Unit.Team;
		Evt.StartWorld = FVector(WallX, WallY, BoardOrigin.Z + 4.0);
		Evt.FacingRad = NormalAngle;
		Evt.MaxAge = 0.35;
		EmitVfx(Evt);
		return true;
	}

	// 2. 前排肉盾：震荡击退前方扇形 (±60°, <=160) 内所有敌方 300 距离
	if (Unit.Archetype == ETcnDemoArchetype::Tank)
	{
		const double ConeRange = 160.0;
		const double CosHalfAngle = FMath::Cos(UE_DOUBLE_PI / 3.0);
		const double FwdX = FMath::Cos(SelfSnap.Facing);
		const double FwdY = FMath::Sin(SelfSnap.Facing);

		struct FHitItem
		{
			FTcnDemoUnitState* Target = nullptr;
			double DirX = 1.0;
			double DirY = 0.0;
		};
		TArray<FHitItem> HitTargets;

		for (FTcnDemoUnitState& Other : Units)
		{
			if (!Other.bAlive || Other.Team == Unit.Team)
			{
				continue;
			}
			FTcnUnitNavSnapshot OtherSnap;
			if (!Sub->TryGetUnitSnapshot(WorldHandle, Other.NavHandle, OtherSnap) || OtherSnap.bInForcedMotion)
			{
				continue;
			}
			const double Dx = OtherSnap.X - SelfSnap.X;
			const double Dy = OtherSnap.Y - SelfSnap.Y;
			const double Dist = FMath::Sqrt(Dx * Dx + Dy * Dy);
			if (Dist > ConeRange + (Unit.CollisionRadius + Other.CollisionRadius) * 0.5)
			{
				continue;
			}
			const double DirX = (Dist > 1e-3) ? (Dx / Dist) : FwdX;
			const double DirY = (Dist > 1e-3) ? (Dy / Dist) : FwdY;
			if (DirX * FwdX + DirY * FwdY >= CosHalfAngle)
			{
				HitTargets.Add({ &Other, DirX, DirY });
			}
		}

		if (HitTargets.Num() == 0)
		{
			return false;
		}

		Unit.Mana = 0.0;
		Unit.SkillCastCount++;
		Unit.AttackAnimTimer = 0.28;
		Unit.LastEvent = FString::Printf(TEXT("释放震荡击退 (%d人)"), HitTargets.Num());
		Metrics.TankKnockbacks++;

		for (const FHitItem& Item : HitTargets)
		{
			FTcnForcedMotionRequest Req;
			Req.Kind = ETcnForcedMotionKind::Knockback;
			Req.DirX = Item.DirX;
			Req.DirY = Item.DirY;
			Req.Distance = 300.0;
			Req.Duration = 0.32;
			Req.ArcHeight = 28.0;
			if (Sub->BeginForcedMotion(WorldHandle, Item.Target->NavHandle, Req))
			{
				Item.Target->HitFlashTimer = 0.2;
				Item.Target->LastEvent = FString::Printf(TEXT("被 #%d 击退 300"), Unit.UnitId);
				Metrics.KnockbackHits++;
			}
		}

		FTcnDemoVfxEvent Evt;
		Evt.Kind = ETcnDemoVfxKind::KnockbackWave;
		Evt.Team = Unit.Team;
		Evt.StartWorld = FVector(SelfSnap.X, SelfSnap.Y, BoardOrigin.Z + 6.0);
		Evt.FacingRad = SelfSnap.Facing;
		Evt.Range = ConeRange + 30.0;
		Evt.MaxAge = 0.36;
		EmitVfx(Evt);
		return true;
	}

	// 3. 近战输出：随机选距离 > 500 且身后有空位的敌方（无则降级最远）跳背
	if (Unit.Archetype == ETcnDemoArchetype::Melee)
	{
		struct FLeapCand
		{
			FTcnDemoUnitState* Target = nullptr;
			FVector Landing = FVector::ZeroVector;
			double Dist = 0.0;
			double BehindDist = 64.0;
		};
		TArray<FLeapCand> FarCands;
		TArray<FLeapCand> FallbackCands;

		for (FTcnDemoUnitState& Other : Units)
		{
			if (!Other.bAlive || Other.Team == Unit.Team)
			{
				continue;
			}
			FTcnUnitNavSnapshot OtherSnap;
			if (!Sub->TryGetUnitSnapshot(WorldHandle, Other.NavHandle, OtherSnap) || OtherSnap.bInForcedMotion)
			{
				continue;
			}
			const double BehindDist = (Unit.CollisionRadius + Other.CollisionRadius) * 0.55 + 14.0;
			FVector LandingSpot = FVector::ZeroVector;
			if (!Sub->QueryBehindLandingSpot(WorldHandle, Unit.NavHandle, Other.NavHandle, BehindDist, LandingSpot))
			{
				continue;
			}
			const double Dist = Dist2D(SelfSnap.X, SelfSnap.Y, OtherSnap.X, OtherSnap.Y);
			FLeapCand Cand{ &Other, LandingSpot, Dist, BehindDist };
			if (Dist > 500.0)
			{
				FarCands.Add(Cand);
			}
			else
			{
				FallbackCands.Add(Cand);
			}
		}

		FLeapCand Chosen;
		bool bHasChosen = false;
		bool bUsedFallback = false;
		if (FarCands.Num() > 0)
		{
			Chosen = FarCands[Rng.NextInt(FarCands.Num())];
			bHasChosen = true;
		}
		else if (FallbackCands.Num() > 0)
		{
			FallbackCands.Sort([](const FLeapCand& A, const FLeapCand& B) { return A.Dist > B.Dist; });
			Chosen = FallbackCands[0];
			bHasChosen = true;
			bUsedFallback = true;
		}

		if (!bHasChosen)
		{
			return false;
		}

		FTcnForcedMotionRequest Req;
		Req.Kind = ETcnForcedMotionKind::LeapBehind;
		Req.ReferenceTarget = Chosen.Target->NavHandle;
		Req.BehindDistance = Chosen.BehindDist;
		Req.Duration = 0.38;
		Req.ArcHeight = FMath::Min(180.0, 65.0 + Chosen.Dist * 0.14);

		if (!Sub->BeginForcedMotion(WorldHandle, Unit.NavHandle, Req))
		{
			return false;
		}

		Unit.Mana = 0.0;
		Unit.SkillCastCount++;
		Unit.PendingLeapTargetId = Chosen.Target->UnitId;
		Unit.LastEvent = bUsedFallback
			? FString::Printf(TEXT("暗影跳背(降级最远)→#%d"), Chosen.Target->UnitId)
			: FString::Printf(TEXT("暗影跳背(>500)→#%d"), Chosen.Target->UnitId);
		Metrics.MeleeLeaps++;
		if (bUsedFallback)
		{
			Metrics.MeleeFallbackLeaps++;
		}

		FTcnDemoVfxEvent Evt;
		Evt.Kind = ETcnDemoVfxKind::MeleeLeap;
		Evt.Team = Unit.Team;
		Evt.StartWorld = FVector(SelfSnap.X, SelfSnap.Y, BoardOrigin.Z + 22.0);
		Evt.EndWorld = FVector(Chosen.Landing.X, Chosen.Landing.Y, BoardOrigin.Z + 22.0);
		Evt.MaxAge = 0.45;
		EmitVfx(Evt);
		return true;
	}

	return false;
}

void FTcnDemoCombatRules::PerformAttack(
	FTcnDemoUnitState& Attacker,
	const FTcnUnitNavSnapshot& AttackerSnap,
	FTcnDemoUnitState& Target,
	const FTcnUnitNavSnapshot& TargetSnap)
{
	Attacker.AttackCooldown = (Attacker.AttackSpeed > 0.0) ? (1.0 / Attacker.AttackSpeed) : 1.0;
	Attacker.AttackAnimTimer = 0.24;

	if (Attacker.bIsRanged)
	{
		FTcnDemoProjectile Proj;
		Proj.SourceUnitId = Attacker.UnitId;
		Proj.TargetUnitId = Target.UnitId;
		Proj.Team = Attacker.Team;
		Proj.WorldPos = FVector(AttackerSnap.X, AttackerSnap.Y, BoardOrigin.Z + 26.0);
		Proj.TargetWorldPos = FVector(TargetSnap.X, TargetSnap.Y, BoardOrigin.Z + 26.0);
		Proj.Damage = Attacker.Damage;
		Proj.Speed = Attacker.ProjectileSpeed;
		Proj.bAlive = true;
		Projectiles.Add(Proj);
	}
	else
	{
		ApplyDamage(Attacker.Team, Target, Attacker.Damage);
		GainMana(Attacker, 10.0);

		FTcnDemoVfxEvent Evt;
		Evt.Kind = ETcnDemoVfxKind::MeleeSwing;
		Evt.Team = Attacker.Team;
		Evt.StartWorld = FVector(AttackerSnap.X, AttackerSnap.Y, BoardOrigin.Z + 24.0);
		Evt.EndWorld = FVector(TargetSnap.X, TargetSnap.Y, BoardOrigin.Z + 24.0);
		Evt.MaxAge = 0.14;
		EmitVfx(Evt);
	}
}

void FTcnDemoCombatRules::ApplyDamage(ETcnDemoTeam AttackerTeam, FTcnDemoUnitState& Target, double DamageAmount)
{
	if (!Target.bAlive)
	{
		return;
	}

	Target.Hp -= DamageAmount;
	Target.HitFlashTimer = 0.14;
	if (AttackerTeam == ETcnDemoTeam::Blue)
	{
		Metrics.BlueDamageDealt += DamageAmount;
	}
	else
	{
		Metrics.RedDamageDealt += DamageAmount;
	}

	if (Target.Hp <= 0.0)
	{
		Target.Hp = 0.0;
		Target.bAlive = false;
		Target.bSelected = false;
		Target.bIsAttackingStationary = false;
		if (UTcnNavSubsystem* Sub = NavSubsystem.Get())
		{
			if (WorldHandle.IsValid() && Target.NavHandle.IsValid())
			{
				Sub->UnregisterUnit(WorldHandle, Target.NavHandle);
			}
		}
		Target.NavHandle = FTcnUnitHandle();
	}
}

void FTcnDemoCombatRules::GainMana(FTcnDemoUnitState& Unit, double Amount)
{
	if (Unit.bAlive)
	{
		Unit.Mana = FMath::Min(Unit.MaxMana, Unit.Mana + Amount);
	}
}

void FTcnDemoCombatRules::UpdateProjectiles()
{
	UTcnNavSubsystem* Sub = NavSubsystem.Get();
	for (int32 Idx = Projectiles.Num() - 1; Idx >= 0; --Idx)
	{
		FTcnDemoProjectile& Proj = Projectiles[Idx];
		if (!Proj.bAlive)
		{
			Projectiles.RemoveAtSwap(Idx);
			continue;
		}

		FTcnDemoUnitState* Target = FindUnitById(Proj.TargetUnitId);
		if (Target && Target->bAlive && Sub)
		{
			FTcnUnitNavSnapshot TargetSnap;
			if (Sub->TryGetUnitSnapshot(WorldHandle, Target->NavHandle, TargetSnap))
			{
				Proj.TargetWorldPos.X = TargetSnap.X;
				Proj.TargetWorldPos.Y = TargetSnap.Y;
			}
		}

		const double Dx = Proj.TargetWorldPos.X - Proj.WorldPos.X;
		const double Dy = Proj.TargetWorldPos.Y - Proj.WorldPos.Y;
		const double Dist = FMath::Sqrt(Dx * Dx + Dy * Dy);
		const double Step = Proj.Speed * TcnConstants::LogicDt;
		if (Dist <= Step + 12.0)
		{
			if (Target && Target->bAlive)
			{
				ApplyDamage(Proj.Team, *Target, Proj.Damage);
				if (FTcnDemoUnitState* Source = FindUnitById(Proj.SourceUnitId))
				{
					GainMana(*Source, 10.0);
				}
			}
			Projectiles.RemoveAtSwap(Idx);
		}
		else if (Dist > 1e-4)
		{
			Proj.WorldPos.X += (Dx / Dist) * Step;
			Proj.WorldPos.Y += (Dy / Dist) * Step;
		}
	}
}

void FTcnDemoCombatRules::UpdateWallVisuals()
{
	for (int32 Idx = WallVisuals.Num() - 1; Idx >= 0; --Idx)
	{
		WallVisuals[Idx].Remaining -= TcnConstants::LogicDt;
		if (WallVisuals[Idx].Remaining <= 0.0)
		{
			WallVisuals.RemoveAtSwap(Idx);
		}
	}
}

void FTcnDemoCombatRules::TickVisualEffects(double DeltaTime)
{
	for (int32 Idx = VfxEvents.Num() - 1; Idx >= 0; --Idx)
	{
		VfxEvents[Idx].Age += DeltaTime;
		if (VfxEvents[Idx].Age >= VfxEvents[Idx].MaxAge)
		{
			VfxEvents.RemoveAtSwap(Idx);
		}
	}
}

void FTcnDemoCombatRules::EmitVfx(const FTcnDemoVfxEvent& Event)
{
	VfxEvents.Add(Event);
}

const FTcnDemoTeamStats& FTcnDemoCombatRules::GetTeamStats(ETcnDemoTeam Team) const
{
	return (Team == ETcnDemoTeam::Blue) ? BlueTeamStats : RedTeamStats;
}

void FTcnDemoCombatRules::GetAliveCounts(int32& OutBlueAlive, int32& OutRedAlive) const
{
	OutBlueAlive = 0;
	OutRedAlive = 0;
	for (const FTcnDemoUnitState& Unit : Units)
	{
		if (!Unit.bAlive)
		{
			continue;
		}
		if (Unit.Team == ETcnDemoTeam::Blue)
		{
			++OutBlueAlive;
		}
		else
		{
			++OutRedAlive;
		}
	}
}

TArray<int32> FTcnDemoCombatRules::GetSelectedUnitIds() const
{
	TArray<int32> Result;
	for (const FTcnDemoUnitState& Unit : Units)
	{
		if (Unit.bAlive && Unit.bSelected)
		{
			Result.Add(Unit.UnitId);
		}
	}
	return Result;
}

const FTcnDemoUnitState* FTcnDemoCombatRules::FindUnitById(int32 UnitId) const
{
	if (UnitId == INDEX_NONE)
	{
		return nullptr;
	}
	for (const FTcnDemoUnitState& Unit : Units)
	{
		if (Unit.UnitId == UnitId)
		{
			return &Unit;
		}
	}
	return nullptr;
}

FTcnDemoUnitState* FTcnDemoCombatRules::FindUnitById(int32 UnitId)
{
	if (UnitId == INDEX_NONE)
	{
		return nullptr;
	}
	for (FTcnDemoUnitState& Unit : Units)
	{
		if (Unit.UnitId == UnitId)
		{
			return &Unit;
		}
	}
	return nullptr;
}

FTcnDemoUnitState* FTcnDemoCombatRules::FindUnitByHandle(FTcnUnitHandle Handle)
{
	if (!Handle.IsValid())
	{
		return nullptr;
	}
	for (FTcnDemoUnitState& Unit : Units)
	{
		if (Unit.bAlive && Unit.NavHandle == Handle)
		{
			return &Unit;
		}
	}
	return nullptr;
}

bool FTcnDemoCombatRules::GetUnitInterpolatedPose(int32 UnitId, FTcnUnitInterpolatedPose& OutPose) const
{
	const FTcnDemoUnitState* Unit = FindUnitById(UnitId);
	const UTcnNavSubsystem* Sub = NavSubsystem.Get();
	if (!Unit || !Unit->bAlive || !Sub || !WorldHandle.IsValid())
	{
		return false;
	}
	OutPose = Sub->GetUnitInterpolatedPose(WorldHandle, Unit->NavHandle);
	return OutPose.Handle.IsValid();
}

bool FTcnDemoCombatRules::GetUnitNavSnapshot(int32 UnitId, FTcnUnitNavSnapshot& OutSnapshot) const
{
	const FTcnDemoUnitState* Unit = FindUnitById(UnitId);
	const UTcnNavSubsystem* Sub = NavSubsystem.Get();
	if (!Unit || !Unit->bAlive || !Sub || !WorldHandle.IsValid())
	{
		return false;
	}
	return Sub->TryGetUnitSnapshot(WorldHandle, Unit->NavHandle, OutSnapshot);
}

FTcnWorldDiagnostics FTcnDemoCombatRules::GetNavDiagnostics() const
{
	if (const UTcnNavSubsystem* Sub = NavSubsystem.Get())
	{
		if (WorldHandle.IsValid())
		{
			return Sub->GetWorldDiagnostics(WorldHandle);
		}
	}
	return FTcnWorldDiagnostics();
}

int32 FTcnDemoCombatRules::GetFrameCount() const
{
	if (const UTcnNavSubsystem* Sub = NavSubsystem.Get())
	{
		if (WorldHandle.IsValid())
		{
			return Sub->GetWorldFrameCount(WorldHandle);
		}
	}
	return 0;
}

double FTcnDemoCombatRules::GetSimTime() const
{
	if (const UTcnNavSubsystem* Sub = NavSubsystem.Get())
	{
		if (WorldHandle.IsValid())
		{
			return Sub->GetWorldSimTime(WorldHandle);
		}
	}
	return 0.0;
}

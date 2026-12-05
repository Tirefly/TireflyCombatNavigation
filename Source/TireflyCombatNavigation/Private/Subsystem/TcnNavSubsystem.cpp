// Copyright Tirefly. All Rights Reserved.

#include "Subsystem/TcnNavSubsystem.h"

#include "Engine/World.h"
#include "StaticProvider/TcnGridNavProvider.h"
#include "StaticProvider/TcnRecastNavProvider.h"
#include "TcnLogChannel.h"
#include "Types/TcnConstants.h"

DECLARE_CYCLE_STAT(TEXT("TcnNavSubsystem Tick"), STAT_TcnNavSubsystem_Tick, STATGROUP_Game);

void UTcnNavSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ManagedWorlds.Reset();
	FreeWorldIndices.Reset();
	ActiveWorldCount = 0;
}

void UTcnNavSubsystem::Deinitialize()
{
	ManagedWorlds.Reset();
	FreeWorldIndices.Reset();
	ActiveWorldCount = 0;
	Super::Deinitialize();
}

void UTcnNavSubsystem::Tick(float DeltaTime)
{
	SCOPE_CYCLE_COUNTER(STAT_TcnNavSubsystem_Tick);

	if (ActiveWorldCount <= 0)
	{
		return;
	}

	// 单帧 DeltaTime 上限 0.1s（最多追赶 3~4 个 30Hz 逻辑帧），防止卡顿雪崩
	const double ClampedDt = FMath::Clamp(static_cast<double>(DeltaTime), 0.0, 0.1);

	for (int32 Index = 0; Index < ManagedWorlds.Num(); ++Index)
	{
		FManagedNavWorld& Managed = ManagedWorlds[Index];
		if (!Managed.bActive || !Managed.bAutoTick)
		{
			continue;
		}

		FTcnNavWorldHandle WorldHandle;
		WorldHandle.Index = static_cast<uint32>(Index);
		WorldHandle.Generation = Managed.Generation;

		Managed.FixedAccumulator += ClampedDt;
		int32 StepsThisTick = 0;
		constexpr int32 MaxStepsPerTick = 4;

		while (Managed.FixedAccumulator >= TcnConstants::LogicDt && StepsThisTick < MaxStepsPerTick)
		{
			Managed.FixedAccumulator -= TcnConstants::LogicDt;
			StepManagedWorldOnce(WorldHandle, Managed);
			++StepsThisTick;
		}
	}
}

TStatId UTcnNavSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTcnNavSubsystem, STATGROUP_Tickables);
}

ETickableTickType UTcnNavSubsystem::GetTickableTickType() const
{
	return ETickableTickType::Conditional;
}

bool UTcnNavSubsystem::IsTickable() const
{
	return ActiveWorldCount > 0;
}

FTcnNavWorldHandle UTcnNavSubsystem::CreateNavWorld(const FTcnWorldInitParams& InitParams)
{
	uint32 SlotIndex = 0u;
	if (FreeWorldIndices.Num() > 0)
	{
		SlotIndex = FreeWorldIndices.Pop(EAllowShrinking::No);
	}
	else
	{
		SlotIndex = static_cast<uint32>(ManagedWorlds.AddDefaulted());
	}

	FManagedNavWorld& Managed = ManagedWorlds[SlotIndex];
	const uint32 PrevGen = Managed.Generation;
	Managed = FManagedNavWorld{};
	Managed.Generation = (PrevGen == 0u || PrevGen == MAX_uint32) ? 1u : (PrevGen + 1u);
	Managed.bActive = true;
	Managed.bAutoTick = true;
	Managed.BoardOrigin = InitParams.BoardOrigin;
	Managed.FixedAccumulator = 0.0;

	const int32 GridW = FMath::Max(4, InitParams.Config.GridWidth);
	const int32 GridH = FMath::Max(4, InitParams.Config.GridHeight);
	const double CellSize = FMath::Max(1.0, InitParams.Config.CellSize);

	if (InitParams.bUseRecastNavMesh)
	{
		TUniquePtr<FTcnRecastNavProvider> RecastProvider = MakeUnique<FTcnRecastNavProvider>();
		RecastProvider->Initialize(
			GetWorld(),
			GridW,
			GridH,
			CellSize,
			InitParams.BoardOrigin,
			InitParams.RecastQueryExtent);
		Managed.StaticProvider = MoveTemp(RecastProvider);
	}
	else
	{
		TUniquePtr<FTcnGridNavProvider> GridProvider = MakeUnique<FTcnGridNavProvider>(
			GridW,
			GridH,
			CellSize,
			InitParams.BoardOrigin.Z);
		Managed.StaticProvider = MoveTemp(GridProvider);
	}

	FTcnWorldConfig WorldConfig = InitParams.Config;
	WorldConfig.GridWidth = GridW;
	WorldConfig.GridHeight = GridH;
	WorldConfig.CellSize = CellSize;
	WorldConfig.BoardOriginZ = InitParams.BoardOrigin.Z;

	Managed.KernelWorld.Initialize(WorldConfig, Managed.StaticProvider.Get());
	++ActiveWorldCount;

	FTcnNavWorldHandle OutHandle;
	OutHandle.Index = SlotIndex;
	OutHandle.Generation = Managed.Generation;
	return OutHandle;
}

void UTcnNavSubsystem::DestroyNavWorld(FTcnNavWorldHandle WorldHandle)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return;
	}

	Managed->KernelWorld.ResetSimulation();
	Managed->StaticProvider.Reset();
	Managed->PrevPoses.Reset();
	Managed->bActive = false;
	FreeWorldIndices.Add(WorldHandle.Index);
	ActiveWorldCount = FMath::Max(0, ActiveWorldCount - 1);
}

bool UTcnNavSubsystem::IsNavWorldValid(FTcnNavWorldHandle WorldHandle) const
{
	return FindManagedWorld(WorldHandle) != nullptr;
}

void UTcnNavSubsystem::ResetNavWorld(FTcnNavWorldHandle WorldHandle)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return;
	}
	Managed->KernelWorld.ResetSimulation();
	Managed->PrevPoses.Reset();
	Managed->FixedAccumulator = 0.0;
}

void UTcnNavSubsystem::SetNavWorldAutoTick(FTcnNavWorldHandle WorldHandle, bool bEnableAutoTick)
{
	if (FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		Managed->bAutoTick = bEnableAutoTick;
	}
}

void UTcnNavSubsystem::StepNavWorldFixedFrame(FTcnNavWorldHandle WorldHandle)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return;
	}
	StepManagedWorldOnce(WorldHandle, *Managed);
}

void UTcnNavSubsystem::ApplyTuningOverride(FTcnNavWorldHandle WorldHandle, const FTcnNavTuningParams& TuningParams)
{
	if (FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		Managed->KernelWorld.ApplyTuningOverride(TuningParams);
	}
}

void UTcnNavSubsystem::ApplyTuningDataAsset(FTcnNavWorldHandle WorldHandle, const UTcnNavTuningDataAsset* TuningAsset)
{
	if (!TuningAsset)
	{
		return;
	}
	ApplyTuningOverride(WorldHandle, TuningAsset->Tuning);
}

void UTcnNavSubsystem::RefreshStaticNavBounds(FTcnNavWorldHandle WorldHandle, const FBox& WorldBounds)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || !Managed->StaticProvider)
	{
		return;
	}

	int32 MinX = 0;
	int32 MinY = 0;
	int32 MaxX = -1;
	int32 MaxY = -1;
	if (Managed->StaticProvider->RefreshBounds(WorldBounds, MinX, MinY, MaxX, MaxY))
	{
		Managed->KernelWorld.SyncStaticTerrainRect(MinX, MinY, MaxX, MaxY);
	}
}

void UTcnNavSubsystem::AddStaticObstacleRect(
	FTcnNavWorldHandle WorldHandle,
	int32 MinX,
	int32 MinY,
	int32 MaxX,
	int32 MaxY)
{
	if (FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		Managed->KernelWorld.AddStaticObstacleRect(MinX, MinY, MaxX, MaxY);
	}
}

FTcnUnitHandle UTcnNavSubsystem::RegisterUnit(
	FTcnNavWorldHandle WorldHandle,
	const FTcnUnitSpawnParams& SpawnParams)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return FTcnUnitHandle{};
	}

	FTcnUnitSpawnParams LocalParams = SpawnParams;
	LocalParams.X -= Managed->BoardOrigin.X;
	LocalParams.Y -= Managed->BoardOrigin.Y;

	const FTcnUnitHandle UnitHandle = Managed->KernelWorld.RegisterUnit(LocalParams);
	if (UnitHandle.IsValid())
	{
		FTcnUnitNavSnapshot Snap;
		if (Managed->KernelWorld.GetUnitSnapshot(UnitHandle, Snap))
		{
			FPrevUnitPose Pose;
			Pose.LocalX = Snap.X;
			Pose.LocalY = Snap.Y;
			Pose.SurfaceZ = Snap.Z;
			Pose.Facing = Snap.Facing;
			Managed->PrevPoses.Add(UnitHandle.Index, Pose);
		}
	}
	return UnitHandle;
}

void UTcnNavSubsystem::UnregisterUnit(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return;
	}
	Managed->KernelWorld.UnregisterUnit(UnitHandle);
	Managed->PrevPoses.Remove(UnitHandle.Index);
}

void UTcnNavSubsystem::SetUnitTarget(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle,
	FTcnUnitHandle TargetHandle)
{
	if (FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		Managed->KernelWorld.SetUnitTarget(UnitHandle, TargetHandle);
	}
}

void UTcnNavSubsystem::SetUnitMoveGoal(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle,
	FVector2D WorldGoal)
{
	if (FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		Managed->KernelWorld.IssueMoveOrder(
			UnitHandle,
			WorldGoal.X - Managed->BoardOrigin.X,
			WorldGoal.Y - Managed->BoardOrigin.Y);
	}
}

void UTcnNavSubsystem::IssueGroupOrder(FTcnNavWorldHandle WorldHandle, const FTcnGroupOrderParams& Params)
{
	if (FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		FTcnGroupOrderParams LocalParams = Params;
		LocalParams.GoalX -= Managed->BoardOrigin.X;
		LocalParams.GoalY -= Managed->BoardOrigin.Y;
		Managed->KernelWorld.IssueGroupOrder(LocalParams);
	}
}

void UTcnNavSubsystem::ClearUnitOrder(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle)
{
	if (FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		Managed->KernelWorld.StopUnit(UnitHandle);
	}
}

void UTcnNavSubsystem::UpdateUnitDynamicStats(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle,
	const FTcnUnitDynamicStats& Stats)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return;
	}
	if (Stats.MoveSpeed >= 0.0)
	{
		Managed->KernelWorld.SetUnitMoveSpeed(UnitHandle, Stats.MoveSpeed);
	}
	if (Stats.EngageRange >= 0.0)
	{
		Managed->KernelWorld.SetUnitEngageRange(UnitHandle, Stats.EngageRange);
	}
	if (Stats.bUpdateHoldPosition)
	{
		Managed->KernelWorld.SetUnitHoldPosition(UnitHandle, Stats.bHoldPosition);
	}
}

FTcnRetargetResult UTcnNavSubsystem::EvaluateRetargetCandidates(
	FTcnNavWorldHandle WorldHandle,
	const FTcnRetargetRequest& Request)
{
	if (FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		return Managed->KernelWorld.EvaluateRetargetCandidates(Request);
	}
	return FTcnRetargetResult{};
}

bool UTcnNavSubsystem::BeginForcedMotion(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle,
	const FTcnForcedMotionRequest& Request)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return false;
	}
	return Managed->KernelWorld.BeginForcedMotion(UnitHandle, Request);
}

bool UTcnNavSubsystem::QueryBehindLandingSpot(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle JumperHandle,
	FTcnUnitHandle ReferenceTargetHandle,
	double BehindDistance,
	FVector& OutWorldLocation) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return false;
	}

	double LocalX = 0.0;
	double LocalY = 0.0;
	if (!Managed->KernelWorld.QueryBehindLandingSpot(
		JumperHandle,
		ReferenceTargetHandle,
		BehindDistance,
		LocalX,
		LocalY))
	{
		return false;
	}

	const double SurfaceZ = Managed->StaticProvider
		? Managed->StaticProvider->SampleSurfaceHeightZ(LocalX, LocalY)
		: Managed->BoardOrigin.Z;
	OutWorldLocation = FVector(LocalX + Managed->BoardOrigin.X, LocalY + Managed->BoardOrigin.Y, SurfaceZ);
	return true;
}

FTcnDynamicWallHandle UTcnNavSubsystem::AddDynamicWall(
	FTcnNavWorldHandle WorldHandle,
	const FTcnDynamicWallParams& Params)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return FTcnDynamicWallHandle{};
	}

	FTcnDynamicWallParams LocalParams = Params;
	LocalParams.CenterX -= Managed->BoardOrigin.X;
	LocalParams.CenterY -= Managed->BoardOrigin.Y;

	const FTcnDynamicWallHandle WallHandle = Managed->KernelWorld.AddDynamicWall(LocalParams);
	DispatchPendingEvents(WorldHandle, *Managed);
	return WallHandle;
}

void UTcnNavSubsystem::RemoveDynamicWall(FTcnNavWorldHandle WorldHandle, FTcnDynamicWallHandle WallHandle)
{
	if (FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		Managed->KernelWorld.RemoveDynamicWall(WallHandle);
	}
}

FTcnUnitNavSnapshot UTcnNavSubsystem::GetUnitSnapshot(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle) const
{
	FTcnUnitNavSnapshot OutSnapshot;
	TryGetUnitSnapshot(WorldHandle, UnitHandle, OutSnapshot);
	return OutSnapshot;
}

bool UTcnNavSubsystem::TryGetUnitSnapshot(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle,
	FTcnUnitNavSnapshot& OutSnapshot) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return false;
	}

	if (!Managed->KernelWorld.GetUnitSnapshot(UnitHandle, OutSnapshot))
	{
		return false;
	}

	OutSnapshot.X += Managed->BoardOrigin.X;
	OutSnapshot.Y += Managed->BoardOrigin.Y;
	return true;
}

FTcnUnitInterpolatedPose UTcnNavSubsystem::GetUnitInterpolatedPose(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle) const
{
	FTcnUnitInterpolatedPose OutPose;
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return OutPose;
	}

	FTcnUnitNavSnapshot Curr;
	if (!Managed->KernelWorld.GetUnitSnapshot(UnitHandle, Curr))
	{
		return OutPose;
	}

	const double Alpha = Managed->bAutoTick
		? FMath::Clamp(Managed->FixedAccumulator / TcnConstants::LogicDt, 0.0, 1.0)
		: 1.0;

	double InterpLocalX = Curr.X;
	double InterpLocalY = Curr.Y;
	double InterpZ = Curr.Z;
	double InterpFacing = Curr.Facing;

	if (const FPrevUnitPose* Prev = Managed->PrevPoses.Find(UnitHandle.Index))
	{
		InterpLocalX = FMath::Lerp(Prev->LocalX, Curr.X, Alpha);
		InterpLocalY = FMath::Lerp(Prev->LocalY, Curr.Y, Alpha);
		InterpZ = FMath::Lerp(Prev->SurfaceZ, Curr.Z, Alpha);

		const double DeltaAngle = FMath::FindDeltaAngleRadians(Prev->Facing, Curr.Facing);
		InterpFacing = Prev->Facing + DeltaAngle * Alpha;
	}

	OutPose.Handle = UnitHandle;
	OutPose.Location = FVector(
		InterpLocalX + Managed->BoardOrigin.X,
		InterpLocalY + Managed->BoardOrigin.Y,
		InterpZ);
	OutPose.YawDegrees = FMath::RadiansToDegrees(InterpFacing);
	OutPose.Velocity = FVector(Curr.Vx, Curr.Vy, 0.0);
	OutPose.bInForcedMotion = Curr.bInForcedMotion;
	OutPose.bInRetreatReview = Curr.bInRetreatReview;
	OutPose.bIsBypassing = Curr.bIsBypassing;
	return OutPose;
}

FTcnWorldDiagnostics UTcnNavSubsystem::GetWorldDiagnostics(FTcnNavWorldHandle WorldHandle) const
{
	if (const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		return Managed->KernelWorld.GetDiagnostics();
	}
	return FTcnWorldDiagnostics{};
}

int32 UTcnNavSubsystem::GetWorldFrameCount(FTcnNavWorldHandle WorldHandle) const
{
	if (const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		return Managed->KernelWorld.GetFrameCount();
	}
	return 0;
}

double UTcnNavSubsystem::GetWorldSimTime(FTcnNavWorldHandle WorldHandle) const
{
	if (const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		return Managed->KernelWorld.GetSimTime();
	}
	return 0.0;
}

FVector UTcnNavSubsystem::GetWorldBoardOrigin(FTcnNavWorldHandle WorldHandle) const
{
	if (const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		return Managed->BoardOrigin;
	}
	return FVector::ZeroVector;
}

const FTcnNavWorld* UTcnNavSubsystem::FindNavWorldNative(FTcnNavWorldHandle WorldHandle) const
{
	if (const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		return &Managed->KernelWorld;
	}
	return nullptr;
}

void UTcnNavSubsystem::GetActiveWorldHandles(TArray<FTcnNavWorldHandle>& OutHandles) const
{
	OutHandles.Reset();
	for (int32 Index = 0; Index < ManagedWorlds.Num(); ++Index)
	{
		if (ManagedWorlds[Index].bActive)
		{
			FTcnNavWorldHandle Handle;
			Handle.Index = static_cast<uint32>(Index);
			Handle.Generation = ManagedWorlds[Index].Generation;
			OutHandles.Add(Handle);
		}
	}
}

UTcnNavSubsystem::FManagedNavWorld* UTcnNavSubsystem::FindManagedWorld(FTcnNavWorldHandle Handle)
{
	if (!Handle.IsValid() || Handle.Index >= static_cast<uint32>(ManagedWorlds.Num()))
	{
		return nullptr;
	}
	FManagedNavWorld& Managed = ManagedWorlds[Handle.Index];
	return (Managed.bActive && Managed.Generation == Handle.Generation) ? &Managed : nullptr;
}

const UTcnNavSubsystem::FManagedNavWorld* UTcnNavSubsystem::FindManagedWorld(FTcnNavWorldHandle Handle) const
{
	if (!Handle.IsValid() || Handle.Index >= static_cast<uint32>(ManagedWorlds.Num()))
	{
		return nullptr;
	}
	const FManagedNavWorld& Managed = ManagedWorlds[Handle.Index];
	return (Managed.bActive && Managed.Generation == Handle.Generation) ? &Managed : nullptr;
}

void UTcnNavSubsystem::CapturePrevPoses(FManagedNavWorld& Managed)
{
	const TArray<FTcnUnitRecord>& Units = Managed.KernelWorld.GetUnits();
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		const FTcnUnitRecord& Unit = Units[Index];
		if (!Unit.bActive)
		{
			continue;
		}
		FPrevUnitPose& Pose = Managed.PrevPoses.FindOrAdd(static_cast<uint32>(Index));
		Pose.LocalX = Unit.X;
		Pose.LocalY = Unit.Y;
		Pose.SurfaceZ = Unit.Z;
		Pose.Facing = Unit.Facing;
	}
}

void UTcnNavSubsystem::StepManagedWorldOnce(FTcnNavWorldHandle WorldHandle, FManagedNavWorld& Managed)
{
	CapturePrevPoses(Managed);
	Managed.KernelWorld.StepFixedFrame();
	DispatchPendingEvents(WorldHandle, Managed);
}

void UTcnNavSubsystem::DispatchPendingEvents(FTcnNavWorldHandle WorldHandle, FManagedNavWorld& Managed)
{
	TArray<FTcnKernelReviewStateEvent> ReviewEvents;
	TArray<FTcnKernelForcedMotionEvent> ForcedMotionEvents;
	TArray<FTcnKernelWallDisplacedEvent> WallDisplacedEvents;
	Managed.KernelWorld.ConsumePendingEvents(ReviewEvents, ForcedMotionEvents, WallDisplacedEvents);

	if (OnUnitReviewStateChanged.IsBound())
	{
		for (const FTcnKernelReviewStateEvent& Event : ReviewEvents)
		{
			OnUnitReviewStateChanged.Broadcast(
				WorldHandle,
				Event.UnitHandle,
				Event.bInReview,
				static_cast<float>(Event.WaitSeconds));
		}
	}

	if (OnForcedMotionCompleted.IsBound())
	{
		for (const FTcnKernelForcedMotionEvent& Event : ForcedMotionEvents)
		{
			const FVector WorldLanding(
				Event.LocalX + Managed.BoardOrigin.X,
				Event.LocalY + Managed.BoardOrigin.Y,
				Event.SurfaceZ);
			OnForcedMotionCompleted.Broadcast(WorldHandle, Event.UnitHandle, Event.Kind, WorldLanding);
		}
	}

	if (OnDynamicWallDisplacedUnits.IsBound())
	{
		for (const FTcnKernelWallDisplacedEvent& Event : WallDisplacedEvents)
		{
			OnDynamicWallDisplacedUnits.Broadcast(WorldHandle, Event.WallHandle, Event.DisplacedUnits);
		}
	}
}

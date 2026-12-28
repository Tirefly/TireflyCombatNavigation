// Copyright Tirefly. All Rights Reserved.

#include "Subsystem/TcnNavSubsystem.h"

#include "Engine/World.h"
#include "Core/TcnRuntimeScope.h"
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

	// 广播中可以重置、销毁或创建导航世界。只推进本帧开始时已存在的模拟。
	struct FTickEntry
	{
		FTcnNavWorldHandle World;
		int64 Simulation;
	};
	TArray<FTickEntry, TInlineAllocator<4>> Entries;
	for (int32 Index = 0; Index < ManagedWorlds.Num(); ++Index)
	{
		FManagedNavWorld& Managed = *ManagedWorlds[Index];
		if (!Managed.bActive || !Managed.bAutoTick)
		{
			continue;
		}

		const FTcnNavWorldHandle Handle{ static_cast<uint32>(Index), Managed.Generation, Managed.Scope };
		Entries.Add(FTickEntry{ Handle, Managed.KernelWorld.GetSimulationId() });
	}
	for (const FTickEntry& Entry : Entries)
	{
		constexpr int32 MaxStepsPerTick = 4;
		for (int32 Step = 0; Step < MaxStepsPerTick; ++Step)
		{
			FManagedNavWorld* Current = FindManagedWorld(Entry.World);
			if (!Current || !Current->bAutoTick || Current->KernelWorld.GetSimulationId() != Entry.Simulation)
			{
				break;
			}
			if (Step == 0)
			{
				Current->FixedAccumulator += ClampedDt;
			}
			if (Current->FixedAccumulator < TcnConstants::LogicDt)
			{
				break;
			}
			Current->FixedAccumulator -= TcnConstants::LogicDt;
			StepManagedWorldOnce(Entry.World, *Current);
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
	const FTcnWorldConfig& Config = InitParams.Config;
	// 未指定物理尺寸的旧调用沿用原有下限，显式尺寸不能被悄然扩大。
	const bool bUseGridExtent = Config.PhysicalSize.IsZero();
	const int32 GridW = bUseGridExtent ? FMath::Max(4, Config.GridWidth) : Config.GridWidth;
	const int32 GridH = bUseGridExtent ? FMath::Max(4, Config.GridHeight) : Config.GridHeight;
	const double CellSize = bUseGridExtent ? FMath::Max(1.0, Config.CellSize) : Config.CellSize;
	if (InitParams.BoardOrigin.ContainsNaN() || !FMath::IsFinite(InitParams.BoardYawDegrees) ||
		!FMath::IsFinite(Config.CellSize) || CellSize < 1.0 ||
		!FTcnPathMap::HasValidCoverage(FIntPoint(GridW, GridH), CellSize, Config.PhysicalSize))
	{
		return FTcnNavWorldHandle::Invalid();
	}

	uint32 SlotIndex = 0u;
	if (FreeWorldIndices.Num() > 0)
	{
		SlotIndex = FreeWorldIndices.Pop(EAllowShrinking::No);
	}
	else
	{
		SlotIndex = static_cast<uint32>(ManagedWorlds.Add(MakeUnique<FManagedNavWorld>()));
	}

	FManagedNavWorld& Managed = *ManagedWorlds[SlotIndex];
	const uint32 PrevGen = Managed.Generation;
	Managed = FManagedNavWorld{};
	Managed.Generation = (PrevGen == 0u || PrevGen == MAX_uint32) ? 1u : (PrevGen + 1u);
	Managed.Scope = TcnRuntimeScope::Allocate();
	Managed.bActive = true;
	Managed.bAutoTick = true;
	Managed.Board = FTcnBoardTransform(InitParams.BoardOrigin, InitParams.BoardYawDegrees);
	Managed.FixedAccumulator = 0.0;

	if (InitParams.bUseRecastNavMesh)
	{
		TUniquePtr<FTcnRecastNavProvider> RecastProvider = MakeUnique<FTcnRecastNavProvider>();
		RecastProvider->Initialize(
			GetWorld(),
			GridW,
			GridH,
			CellSize,
			InitParams.BoardOrigin,
			InitParams.RecastQueryExtent,
			InitParams.BoardYawDegrees,
			Config.PhysicalSize);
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
	OutHandle.Scope = Managed.Scope;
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
	Managed->PendingDispatchCount = 0;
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
	FTcnUnitHandle UnitHandle;
	ETcnRegistrationResult Result;
	TryRegisterUnit(WorldHandle, SpawnParams, UnitHandle, Result);
	return UnitHandle;
}

void UTcnNavSubsystem::UnregisterUnit(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return;
	}
	if (Managed->KernelWorld.UnregisterUnit(UnitHandle))
	{
		Managed->PrevPoses.Remove(UnitHandle.Index);
	}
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
		const FVector2D LocalGoal = Managed->Board.ToLocalXY(WorldGoal);
		Managed->KernelWorld.IssueMoveOrder(UnitHandle, LocalGoal.X, LocalGoal.Y);
	}
}

void UTcnNavSubsystem::IssueGroupOrder(FTcnNavWorldHandle WorldHandle, const FTcnGroupOrderParams& Params)
{
	if (FManagedNavWorld* Managed = FindManagedWorld(WorldHandle))
	{
		FTcnGroupOrderParams LocalParams = Params;
		const FVector2D LocalGoal = Managed->Board.ToLocalXY(FVector2D(Params.GoalX, Params.GoalY));
		LocalParams.GoalX = LocalGoal.X;
		LocalParams.GoalY = LocalGoal.Y;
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
	FTcnForcedMotionRequest LocalRequest = Request;
	const FVector2D LocalDir = Managed->Board.ToLocalVector(FVector2D(Request.DirX, Request.DirY));
	LocalRequest.DirX = LocalDir.X;
	LocalRequest.DirY = LocalDir.Y;
	return Managed->KernelWorld.BeginForcedMotion(UnitHandle, LocalRequest);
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
		: Managed->Board.Origin.Z;
	OutWorldLocation = Managed->Board.AtHeight(FVector2D(LocalX, LocalY), SurfaceZ);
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
	const FVector2D LocalCenter = Managed->Board.ToLocalXY(FVector2D(Params.CenterX, Params.CenterY));
	const FVector2D LocalNormal = Managed->Board.ToLocalVector(FVector2D(Params.NormalX, Params.NormalY));
	LocalParams.CenterX = LocalCenter.X;
	LocalParams.CenterY = LocalCenter.Y;
	LocalParams.NormalX = LocalNormal.X;
	LocalParams.NormalY = LocalNormal.Y;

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
		OutSnapshot = FTcnUnitNavSnapshot{};
		return false;
	}

	if (!Managed->KernelWorld.GetUnitSnapshot(UnitHandle, OutSnapshot))
	{
		return false;
	}

	const FVector2D Position = Managed->Board.ToWorldXY(FVector2D(OutSnapshot.X, OutSnapshot.Y));
	const FVector2D Velocity = Managed->Board.ToWorldVector(FVector2D(OutSnapshot.Vx, OutSnapshot.Vy));
	OutSnapshot.X = Position.X;
	OutSnapshot.Y = Position.Y;
	OutSnapshot.Vx = Velocity.X;
	OutSnapshot.Vy = Velocity.Y;
	OutSnapshot.Facing += Managed->Board.YawRadians;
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
	OutPose.Location = Managed->Board.AtHeight(FVector2D(InterpLocalX, InterpLocalY), InterpZ);
	OutPose.YawDegrees = FMath::RadiansToDegrees(InterpFacing + Managed->Board.YawRadians);
	OutPose.Velocity = FVector(Managed->Board.ToWorldVector(FVector2D(Curr.Vx, Curr.Vy)), 0.0);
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
		return Managed->Board.Origin;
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
		if (ManagedWorlds[Index]->bActive)
		{
			FTcnNavWorldHandle Handle;
			Handle.Index = static_cast<uint32>(Index);
			Handle.Generation = ManagedWorlds[Index]->Generation;
			Handle.Scope = ManagedWorlds[Index]->Scope;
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
	FManagedNavWorld& Managed = *ManagedWorlds[Handle.Index];
	return (Managed.bActive && Managed.Generation == Handle.Generation && Managed.Scope == Handle.Scope) ? &Managed : nullptr;
}

const UTcnNavSubsystem::FManagedNavWorld* UTcnNavSubsystem::FindManagedWorld(FTcnNavWorldHandle Handle) const
{
	if (!Handle.IsValid() || Handle.Index >= static_cast<uint32>(ManagedWorlds.Num()))
	{
		return nullptr;
	}
	const FManagedNavWorld& Managed = *ManagedWorlds[Handle.Index];
	return (Managed.bActive && Managed.Generation == Handle.Generation && Managed.Scope == Handle.Scope) ? &Managed : nullptr;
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

	const int64 SimulationId = Managed.KernelWorld.GetSimulationId();
	Managed.PendingDispatchCount += ReviewEvents.Num() + ForcedMotionEvents.Num() + WallDisplacedEvents.Num();
	// 每条事件广播前重新取世界。上一个回调可能已清场，甚至复用了同一世界槽位。
	auto TakeNext = [this, WorldHandle, SimulationId]() -> FManagedNavWorld*
	{
		FManagedNavWorld* Current = FindManagedWorld(WorldHandle);
		if (!Current || Current->KernelWorld.GetSimulationId() != SimulationId)
		{
			return nullptr;
		}
		--Current->PendingDispatchCount;
		return Current;
	};
	for (const FTcnKernelReviewStateEvent& Event : ReviewEvents)
	{
		const FManagedNavWorld* Current = TakeNext();
		if (!Current)
		{
			return;
		}
		if (OnUnitReviewStateChanged.IsBound() && Current->KernelWorld.IsValidUnit(Event.UnitHandle))
		{
			OnUnitReviewStateChanged.Broadcast(
				WorldHandle,
				Event.UnitHandle,
				Event.bInReview,
				static_cast<float>(Event.WaitSeconds));
		}
	}

	for (const FTcnKernelForcedMotionEvent& Event : ForcedMotionEvents)
	{
		const FManagedNavWorld* Current = TakeNext();
		if (!Current)
		{
			return;
		}
		if (OnForcedMotionCompleted.IsBound() && Current->KernelWorld.IsValidUnit(Event.UnitHandle))
		{
			const FVector WorldLanding = Current->Board.AtHeight(FVector2D(Event.LocalX, Event.LocalY), Event.SurfaceZ);
			OnForcedMotionCompleted.Broadcast(WorldHandle, Event.UnitHandle, Event.Kind, WorldLanding);
		}
	}

	for (FTcnKernelWallDisplacedEvent& Event : WallDisplacedEvents)
	{
		const FManagedNavWorld* Current = TakeNext();
		if (!Current)
		{
			return;
		}
		if (OnDynamicWallDisplacedUnits.IsBound() && Current->KernelWorld.GetPathMap().GetDynamicWall(Event.WallHandle))
		{
			Event.DisplacedUnits.RemoveAll([Current](FTcnUnitHandle Unit)
			{
				return !Current->KernelWorld.IsValidUnit(Unit);
			});
			if (!Event.DisplacedUnits.IsEmpty())
			{
				OnDynamicWallDisplacedUnits.Broadcast(WorldHandle, Event.WallHandle, Event.DisplacedUnits);
			}
		}
	}
}

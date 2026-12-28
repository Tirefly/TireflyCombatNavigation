// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnNavWorld.h"

static FORCEINLINE double TcnDist2D(double Ax, double Ay, double Bx, double By)
{
	const double Dx = Bx - Ax;
	const double Dy = By - Ay;
	return FMath::Sqrt(Dx * Dx + Dy * Dy);
}

FTcnNavWorld::FTcnNavWorld()
{
	Initialize(FTcnWorldConfig{}, nullptr);
}

void FTcnNavWorld::Initialize(const FTcnWorldConfig& InConfig, const ITcnStaticNavProvider* InStaticProvider)
{
	Config = InConfig;
	// 初始化将直接替换整个路径图，原图上的预留索引不再适用。
	ReservedLandings.Reset();
	Tuning = InConfig.Tuning;
	StaticProvider = InStaticProvider;

	if (StaticProvider)
	{
		PathMap.InitializeFromProvider(*StaticProvider, Config.PhysicalSize);
	}
	else
	{
		PathMap.Reset(Config.GridWidth, Config.GridHeight, Config.CellSize, Config.PhysicalSize);
	}

	Config.GridWidth = PathMap.GetWidth();
	Config.GridHeight = PathMap.GetHeight();
	Config.CellSize = PathMap.GetCellSize();
	Config.PhysicalSize = FVector2D(PathMap.GetWorldWidth(), PathMap.GetWorldHeight());
	Pathfinder.Initialize(&PathMap);
	ResetSimulation();
}

void FTcnNavWorld::ResetSimulation()
{
	while (!ReservedLandings.IsEmpty())
	{
		ReleaseLanding(ReservedLandings.Num() - 1);
	}
	for (FTcnUnitRecord& Unit : Units)
	{
		if (Unit.bActive && Unit.FootprintId != INDEX_NONE)
		{
			PathMap.ReleaseFootprint(Unit.FootprintId);
		}
	}
	Units.Reset();
	FreeUnitIndices.Reset();
	Clusters.Reset();
	NextClusterId = 1;
	PathMap.ResetDynamicState();
	Pathfinder.ResetFrameBudget();
	ShuffledActiveIndices.Reset();
	ScratchBlockers.Reset();
	ScratchStationaryBlockers.Reset();

	FrameCount = 0;
	SimTime = 0.0;
	Rng.Seed((Config.RngSeed > 0) ? static_cast<uint32>(Config.RngSeed) : TcnConstants::DefaultRngSeed);
	Diagnostics = FTcnWorldDiagnostics{};
	Diagnostics.bStalledPathRecoveryEnabled = Config.bEnableStalledPathRecovery;
	PendingReviewEvents.Reset();
	PendingForcedMotionEvents.Reset();
	PendingWallDisplacedEvents.Reset();
}

void FTcnNavWorld::ApplyTuningOverride(const FTcnNavTuningParams& InTuning)
{
	Tuning = InTuning;
	Tuning.MinWait = FMath::Clamp(Tuning.MinWait, 0.0, 5.0);
	Tuning.MaxWait = FMath::Clamp(Tuning.MaxWait, Tuning.MinWait, 6.0);
	Tuning.BypassLockFrames = FMath::Max(1, Tuning.BypassLockFrames);
	Tuning.RetargetInterval = FMath::Max(0.01, Tuning.RetargetInterval);
	Tuning.EscapeRetargetInterval = FMath::Max(0.01, Tuning.EscapeRetargetInterval);
	// 严格遵守 v5 不变量：修改等待参数绝不重置正在进行中的 RetreatReview.Since
}

void FTcnNavWorld::AddStaticObstacleRect(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY)
{
	PathMap.AddStaticObstacleRect(MinX, MinY, MaxX, MaxY);
	InvalidateStaticPaths();
}

void FTcnNavWorld::SyncStaticTerrainRect(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY)
{
	if (StaticProvider)
	{
		PathMap.SyncStaticTerrainRect(*StaticProvider, MinX, MinY, MaxX, MaxY);
		InvalidateStaticPaths();
		for (FTcnUnitRecord& Unit : Units)
		{
			if (!Unit.bActive || Unit.ForcedMotion.bActive)
			{
				continue;
			}
			const int32 X = PathMap.WorldToGridX(Unit.X);
			const int32 Y = PathMap.WorldToGridY(Unit.Y);
			if (X >= MinX && X <= MaxX && Y >= MinY && Y <= MaxY)
			{
				Unit.Z = StaticProvider->SampleSurfaceHeightZ(Unit.X, Unit.Y);
			}
		}
	}
}

void FTcnNavWorld::ConsumePendingEvents(
	TArray<FTcnKernelReviewStateEvent>& OutReviewEvents,
	TArray<FTcnKernelForcedMotionEvent>& OutForcedMotionEvents,
	TArray<FTcnKernelWallDisplacedEvent>& OutWallDisplacedEvents)
{
	OutReviewEvents = MoveTemp(PendingReviewEvents);
	OutForcedMotionEvents = MoveTemp(PendingForcedMotionEvents);
	OutWallDisplacedEvents = MoveTemp(PendingWallDisplacedEvents);
	PendingReviewEvents.Reset();
	PendingForcedMotionEvents.Reset();
	PendingWallDisplacedEvents.Reset();
}

ETcnRegistrationResult FTcnNavWorld::CheckUnitRegistration(const FTcnUnitSpawnParams& Params) const
{
	if (Config.PhysicalSize.IsZero())
	{
		return ETcnRegistrationResult::RR_InvalidWorld;
	}
	if (!FMath::IsFinite(Params.X) || !FMath::IsFinite(Params.Y) || !FMath::IsFinite(Params.Facing) ||
		!FMath::IsFinite(Params.CollisionRadius) || Params.CollisionRadius <= 0.0 ||
		!FMath::IsFinite(Params.MoveSpeed) || !FMath::IsFinite(Params.EngageRange) || !FMath::IsFinite(Params.TurnRate))
	{
		return ETcnRegistrationResult::RR_InvalidInput;
	}
	return PathMap.ContainsCircle(FVector2D(Params.X, Params.Y), Params.CollisionRadius)
		? ETcnRegistrationResult::RR_Success
		: ETcnRegistrationResult::RR_OutsideBounds;
}

FTcnUnitHandle FTcnNavWorld::RegisterUnit(
	const FTcnUnitSpawnParams& Params,
	ETcnRegistrationResult* OutResult)
{
	const ETcnRegistrationResult Result = CheckUnitRegistration(Params);
	if (OutResult)
	{
		*OutResult = Result;
	}
	if (Result != ETcnRegistrationResult::RR_Success)
	{
		return FTcnUnitHandle::Invalid();
	}

	uint32 SlotIndex = 0u;
	if (FreeUnitIndices.Num() > 0)
	{
		SlotIndex = FreeUnitIndices.Pop(EAllowShrinking::No);
	}
	else
	{
		SlotIndex = static_cast<uint32>(Units.AddDefaulted());
	}

	FTcnUnitRecord& Unit = Units[SlotIndex];
	const uint32 PrevGen = Unit.Generation;
	Unit = FTcnUnitRecord{};
	Unit.Generation = (PrevGen == 0u || PrevGen == MAX_uint32) ? 1u : (PrevGen + 1u);
	Unit.bActive = true;

	Unit.X = Params.X;
	Unit.Y = Params.Y;
	Unit.Z = StaticProvider ? StaticProvider->SampleSurfaceHeightZ(Params.X, Params.Y) : Config.BoardOriginZ;
	Unit.Facing = Params.Facing;
	Unit.TargetFacing = Params.Facing;
	Unit.CollisionRadius = Params.CollisionRadius;
	Unit.MoveSpeed = FMath::Max(0.0, Params.MoveSpeed);
	Unit.EngageRange = FMath::Max(0.0, Params.EngageRange);
	Unit.TurnRate = Params.TurnRate;
	Unit.Priority = Params.Priority;
	Unit.TurnTier = FMath::Clamp(Params.TurnTier, 0, 15);
	Unit.SepTier = FMath::Clamp(Params.SepTier, 0, 4);
	Unit.CooperationGroupId = (Params.CooperationGroupId > 0) ? static_cast<uint32>(Params.CooperationGroupId) : 0u;
	Unit.bHoldPosition = Params.bHoldPosition;
	Unit.OrderType = Params.bHoldPosition ? ETcnOrderType::Hold : ETcnOrderType::None;
	Unit.GoalX = Unit.X;
	Unit.GoalY = Unit.Y;
	Unit.ResetRecentCells();

	Unit.FootprintId = PathMap.AllocateFootprint(SlotIndex, false);
	PathMap.ReserveUnitFootprintAt(Unit.FootprintId, Unit.X, Unit.Y, Unit.CollisionRadius);
	Unit.LastCellIdx = GetCellIdx(Unit.X, Unit.Y);

	++Diagnostics.ActiveUnitCount;
	ReleaseInvalidLandings();
	return FTcnUnitHandle{ SlotIndex, Unit.Generation, GetSimulationId() };
}

bool FTcnNavWorld::UnregisterUnit(FTcnUnitHandle Handle)
{
	FTcnUnitRecord* Unit = FindUnit(Handle);
	if (!Unit)
	{
		return false;
	}

	// 即时释放细栅格占位（含强制位移半空阵亡时的预约落点），防止幽灵障碍
	if (Unit->FootprintId != INDEX_NONE)
	{
		PathMap.ReleaseFootprint(Unit->FootprintId);
		Unit->FootprintId = INDEX_NONE;
	}

	Unit->bActive = false;
	Unit->Vx = 0.0;
	Unit->Vy = 0.0;
	Unit->Z = 0.0;
	Unit->ForcedMotion = FTcnForcedMotionState{};
	ClearRetreatReview(*Unit);
	Unit->MacroPath.Reset();
	Unit->LocalPath.Reset();
	Unit->TargetHandle = FTcnUnitHandle::Invalid();
	Unit->ClusterId = INDEX_NONE;

	if (Unit->Generation != MAX_uint32)
	{
		FreeUnitIndices.Add(Handle.Index);
	}
	Diagnostics.ActiveUnitCount = FMath::Max(0, Diagnostics.ActiveUnitCount - 1);
	return true;
}

bool FTcnNavWorld::IsValidUnit(FTcnUnitHandle Handle) const
{
	return FindUnit(Handle) != nullptr;
}

bool FTcnNavWorld::SetUnitMoveSpeed(FTcnUnitHandle Handle, double NewMoveSpeed)
{
	FTcnUnitRecord* Unit = FindUnit(Handle);
	if (!Unit)
	{
		return false;
	}
	Unit->MoveSpeed = FMath::Max(0.0, NewMoveSpeed);
	if (Unit->MoveSpeed <= 0.0)
	{
		Unit->Vx = 0.0;
		Unit->Vy = 0.0;
	}
	return true;
}

bool FTcnNavWorld::SetUnitEngageRange(FTcnUnitHandle Handle, double NewEngageRange)
{
	FTcnUnitRecord* Unit = FindUnit(Handle);
	if (!Unit)
	{
		return false;
	}
	Unit->EngageRange = FMath::Max(0.0, NewEngageRange);
	return true;
}

bool FTcnNavWorld::SetUnitHoldPosition(FTcnUnitHandle Handle, bool bHold)
{
	FTcnUnitRecord* Unit = FindUnit(Handle);
	if (!Unit)
	{
		return false;
	}
	Unit->bHoldPosition = bHold;
	if (bHold)
	{
		Unit->OrderType = ETcnOrderType::Hold;
		Unit->Vx = 0.0;
		Unit->Vy = 0.0;
	}
	else if (Unit->OrderType == ETcnOrderType::Hold)
	{
		Unit->OrderType = ETcnOrderType::None;
	}
	return true;
}

bool FTcnNavWorld::SetUnitFacing(FTcnUnitHandle Handle, double NewFacing)
{
	FTcnUnitRecord* Unit = FindUnit(Handle);
	if (!Unit || !FMath::IsFinite(NewFacing))
	{
		return false;
	}
	Unit->Facing = NewFacing;
	Unit->TargetFacing = NewFacing;
	Unit->TurnVelocity = 0.0;
	return true;
}

bool FTcnNavWorld::SetUnitPosition(FTcnUnitHandle Handle, double NewX, double NewY)
{
	FTcnUnitRecord* Unit = FindUnit(Handle);
	if (!Unit || !PathMap.ContainsCircle(FVector2D(NewX, NewY), Unit->CollisionRadius))
	{
		return false;
	}
	Unit->X = NewX;
	Unit->Y = NewY;
	Unit->Z = StaticProvider ? StaticProvider->SampleSurfaceHeightZ(NewX, NewY) : Config.BoardOriginZ;
	if (Unit->FootprintId != INDEX_NONE)
	{
		PathMap.ReserveUnitFootprintAt(Unit->FootprintId, Unit->X, Unit->Y, Unit->CollisionRadius);
	}
	Unit->LastCellIdx = GetCellIdx(Unit->X, Unit->Y);
	ReleaseInvalidLandings();
	return true;
}

bool FTcnNavWorld::IssueMoveOrder(FTcnUnitHandle Handle, double GoalX, double GoalY)
{
	FTcnUnitRecord* Unit = FindUnit(Handle);
	if (!Unit || !FMath::IsFinite(GoalX) || !FMath::IsFinite(GoalY))
	{
		return false;
	}

	Unit->ClusterId = INDEX_NONE;
	Unit->YieldFrames = 0;
	Unit->NavFlags = TcnNavFlags::None;
	Unit->LocalPath.Reset();
	Unit->LocalPathCost = TNumericLimits<int32>::Max();
	Unit->MacroPath.Reset();
	Unit->bIsBypassing = false;
	Unit->BypassSide = 0;
	Unit->BypassLockFrames = 0;
	Unit->LocalRepathCooldown = 0;
	ClearRetreatReview(*Unit);

	const FVector2D Goal = PathMap.ClampCircleCenter(FVector2D(GoalX, GoalY), Unit->CollisionRadius);
	const double ClampedX = Goal.X;
	const double ClampedY = Goal.Y;
	Unit->OrderType = ETcnOrderType::MoveToPoint;
	Unit->TargetHandle = FTcnUnitHandle::Invalid();
	Unit->GoalX = ClampedX;
	Unit->GoalY = ClampedY;
	Unit->RetryCount = InitRetryCount(*Unit, ClampedX, ClampedY);

	if (Unit->MoveSpeed > 0.0 && !Unit->bIsEngagedStationary)
	{
		const double Gdx = ClampedX - Unit->X;
		const double Gdy = ClampedY - Unit->Y;
		const double Gd = FMath::Sqrt(Gdx * Gdx + Gdy * Gdy);
		if (Gd > 1e-3)
		{
			Unit->Vx = (Gdx / Gd) * Unit->MoveSpeed;
			Unit->Vy = (Gdy / Gd) * Unit->MoveSpeed;
			Unit->TargetFacing = FMath::Atan2(Gdy, Gdx);
		}
	}
	return true;
}

void FTcnNavWorld::IssueGroupOrder(const FTcnGroupOrderParams& Params)
{
	if (!FMath::IsFinite(Params.GoalX) || !FMath::IsFinite(Params.GoalY))
	{
		return;
	}
	TArray<FTcnUnitHandle> ValidHandles;
	ValidHandles.Reserve(Params.Units.Num());
	double SumX = 0.0;
	double SumY = 0.0;
	for (const FTcnUnitHandle& Handle : Params.Units)
	{
		if (const FTcnUnitRecord* Unit = FindUnit(Handle))
		{
			ValidHandles.Add(Handle);
			SumX += Unit->X;
			SumY += Unit->Y;
		}
	}
	if (ValidHandles.Num() == 0)
	{
		return;
	}

	const double CenterX = SumX / static_cast<double>(ValidHandles.Num());
	const double CenterY = SumY / static_cast<double>(ValidHandles.Num());

	int32 AssignedClusterId = INDEX_NONE;
	if (ValidHandles.Num() > 1)
	{
		FTcnClusterGroup& Group = Clusters.AddDefaulted_GetRef();
		Group.ClusterId = NextClusterId++;
		Group.GoalX = Params.GoalX;
		Group.GoalY = Params.GoalY;
		Group.CenterX = CenterX;
		Group.CenterY = CenterY;
		Group.Members = ValidHandles;
		AssignedClusterId = Group.ClusterId;
	}

	for (const FTcnUnitHandle& Handle : ValidHandles)
	{
		FTcnUnitRecord* Unit = FindUnit(Handle);
		if (!Unit)
		{
			continue;
		}

		Unit->ClusterId = AssignedClusterId;
		Unit->YieldFrames = 0;
		Unit->NavFlags = TcnNavFlags::None;
		Unit->LocalPath.Reset();
		Unit->LocalPathCost = TNumericLimits<int32>::Max();
		Unit->MacroPath.Reset();
		Unit->bIsBypassing = false;
		Unit->BypassSide = 0;
		Unit->BypassLockFrames = 0;
		Unit->LocalRepathCooldown = 0;
		ClearRetreatReview(*Unit);

		const double Dx = (ValidHandles.Num() > 1) ? FMath::Clamp(Unit->X - CenterX, -180.0, 180.0) : 0.0;
		const double Dy = (ValidHandles.Num() > 1) ? FMath::Clamp(Unit->Y - CenterY, -180.0, 180.0) : 0.0;
		const FVector2D Goal = PathMap.ClampCircleCenter(FVector2D(Params.GoalX + Dx, Params.GoalY + Dy), Unit->CollisionRadius);
		const double Gx = Goal.X;
		const double Gy = Goal.Y;

		Unit->OrderType = ETcnOrderType::MoveToPoint;
		Unit->GoalX = Gx;
		Unit->GoalY = Gy;
		Unit->RetryCount = InitRetryCount(*Unit, Gx, Gy);

		// 预写初始推进意图速度，消除开局第 1 帧随机洗牌导致的后排误判前排站桩
		if (Params.bPrewriteInitialVelocity && Unit->MoveSpeed > 0.0 && !Unit->bIsEngagedStationary)
		{
			const double Gdx = Gx - Unit->X;
			const double Gdy = Gy - Unit->Y;
			const double Gd = FMath::Sqrt(Gdx * Gdx + Gdy * Gdy);
			if (Gd > 1e-3)
			{
				Unit->Vx = (Gdx / Gd) * Unit->MoveSpeed;
				Unit->Vy = (Gdy / Gd) * Unit->MoveSpeed;
				Unit->TargetFacing = FMath::Atan2(Gdy, Gdx);
			}
		}
	}
}

bool FTcnNavWorld::SetUnitTarget(FTcnUnitHandle SelfHandle, FTcnUnitHandle TargetHandle)
{
	FTcnUnitRecord* Unit = FindUnit(SelfHandle);
	// 空句柄代表主动清空目标，过期句柄则不能影响当前指令。
	if (!Unit || (TargetHandle.IsValid() && !FindUnit(TargetHandle)))
	{
		return false;
	}

	const bool bChanged = (Unit->TargetHandle != TargetHandle);
	if (bChanged)
	{
		// 清理过期路径缓存，严禁重置 RetreatReview（遵守 v5 主轴与计时不变量）
		Unit->MacroPath.Reset();
		Unit->LocalPath.Reset();
		Unit->LocalPathCost = TNumericLimits<int32>::Max();
		Unit->bIsBypassing = false;
		Unit->BypassSide = 0;
		Unit->BypassLockFrames = 0;
		Unit->NavFlags = TcnNavFlags::None;
	}

	if (const FTcnUnitRecord* Target = FindUnit(TargetHandle))
	{
		Unit->TargetHandle = TargetHandle;
		if (Unit->OrderType != ETcnOrderType::Hold)
		{
			Unit->OrderType = ETcnOrderType::PursueTarget;
		}
		Unit->LastTargetGoalX = Target->X;
		Unit->LastTargetGoalY = Target->Y;
		if (bChanged)
		{
			Unit->RetryCount = InitRetryCount(*Unit, Target->X, Target->Y);
		}
	}
	else
	{
		Unit->TargetHandle = FTcnUnitHandle::Invalid();
		if (Unit->OrderType == ETcnOrderType::PursueTarget)
		{
			Unit->OrderType = ETcnOrderType::MoveToPoint;
		}
	}
	return true;
}

bool FTcnNavWorld::StopUnit(FTcnUnitHandle Handle)
{
	FTcnUnitRecord* Unit = FindUnit(Handle);
	if (!Unit)
	{
		return false;
	}

	Unit->OrderType = ETcnOrderType::None;
	Unit->TargetHandle = FTcnUnitHandle::Invalid();
	Unit->Vx = 0.0;
	Unit->Vy = 0.0;
	Unit->YieldFrames = 0;
	Unit->MacroPath.Reset();
	Unit->LocalPath.Reset();
	Unit->LocalPathCost = TNumericLimits<int32>::Max();
	Unit->bIsBypassing = false;
	Unit->BypassSide = 0;
	Unit->BypassLockFrames = 0;
	ClearRetreatReview(*Unit);
	return true;
}

bool FTcnNavWorld::GetUnitSnapshot(FTcnUnitHandle Handle, FTcnUnitNavSnapshot& OutSnapshot) const
{
	const FTcnUnitRecord* Unit = FindUnit(Handle);
	if (!Unit)
	{
		OutSnapshot = FTcnUnitNavSnapshot{};
		return false;
	}

	OutSnapshot.Handle = Handle;
	OutSnapshot.X = Unit->X;
	OutSnapshot.Y = Unit->Y;
	OutSnapshot.Z = Unit->Z;
	OutSnapshot.Vx = Unit->Vx;
	OutSnapshot.Vy = Unit->Vy;
	OutSnapshot.Facing = Unit->Facing;
	OutSnapshot.CollisionRadius = Unit->CollisionRadius;
	OutSnapshot.NavFlags = static_cast<int32>(Unit->NavFlags);
	OutSnapshot.bIsBypassing = Unit->bIsBypassing;
	OutSnapshot.BypassSide = Unit->BypassSide;
	OutSnapshot.bInRetreatReview = Unit->RetreatReview.bActive;
	OutSnapshot.bInForcedMotion = Unit->ForcedMotion.bActive;
	OutSnapshot.ForcedMotionKind = Unit->ForcedMotion.Kind;
	return true;
}

FTcnUnitHandle FTcnNavWorld::GetUnitTarget(FTcnUnitHandle Handle) const
{
	const FTcnUnitRecord* Unit = FindUnit(Handle);
	return Unit ? Unit->TargetHandle : FTcnUnitHandle::Invalid();
}

bool FTcnNavWorld::IsUnitInEngageRange(FTcnUnitHandle SelfHandle, FTcnUnitHandle TargetHandle) const
{
	const FTcnUnitRecord* Self = FindUnit(SelfHandle);
	const FTcnUnitRecord* Target = FindUnit(TargetHandle);
	if (!Self || !Target)
	{
		return false;
	}
	return IsInEngageRangeInternal(*Self, *Target);
}

FTcnUnitRecord* FTcnNavWorld::FindUnit(FTcnUnitHandle Handle)
{
	if (!Handle.IsValid() || Handle.Scope != GetSimulationId() || !Units.IsValidIndex(static_cast<int32>(Handle.Index)))
	{
		return nullptr;
	}
	FTcnUnitRecord& Unit = Units[Handle.Index];
	return (Unit.bActive && Unit.Generation == Handle.Generation) ? &Unit : nullptr;
}

const FTcnUnitRecord* FTcnNavWorld::FindUnit(FTcnUnitHandle Handle) const
{
	if (!Handle.IsValid() || Handle.Scope != GetSimulationId() || !Units.IsValidIndex(static_cast<int32>(Handle.Index)))
	{
		return nullptr;
	}
	const FTcnUnitRecord& Unit = Units[Handle.Index];
	return (Unit.bActive && Unit.Generation == Handle.Generation) ? &Unit : nullptr;
}

FTcnUnitHandle FTcnNavWorld::MakeHandle(uint32 UnitIndex) const
{
	if (!Units.IsValidIndex(static_cast<int32>(UnitIndex)) || !Units[UnitIndex].bActive)
	{
		return FTcnUnitHandle::Invalid();
	}
	return FTcnUnitHandle{ UnitIndex, Units[UnitIndex].Generation, GetSimulationId() };
}

int32 FTcnNavWorld::GetCellIdx(double WorldX, double WorldY) const
{
	return PathMap.WorldToGridY(WorldY) * PathMap.GetWidth() + PathMap.WorldToGridX(WorldX);
}

int32 FTcnNavWorld::InitRetryCount(const FTcnUnitRecord& Unit, double GoalX, double GoalY)
{
	const double Dist = TcnDist2D(Unit.X, Unit.Y, GoalX, GoalY);
	if (Dist <= TcnConstants::CloseRetryDist)
	{
		return 2;
	}
	return Rng.NextIntRange(7, 9);
}

bool FTcnNavWorld::IsInEngageRangeInternal(const FTcnUnitRecord& Self, const FTcnUnitRecord& Target, double OverrideRange) const
{
	const double Range = (OverrideRange >= 0.0) ? OverrideRange : Self.EngageRange;
	const double CenterDist = TcnDist2D(Self.X, Self.Y, Target.X, Target.Y);
	return CenterDist <= Range + (Self.CollisionRadius + Target.CollisionRadius) * 0.5;
}

bool FTcnNavWorld::AreCooperators(const FTcnUnitRecord& A, const FTcnUnitRecord& B) const
{
	return A.CooperationGroupId != 0u && A.CooperationGroupId == B.CooperationGroupId;
}

FTcnClusterGroup* FTcnNavWorld::FindClusterById(int32 ClusterId)
{
	if (ClusterId == INDEX_NONE)
	{
		return nullptr;
	}
	for (FTcnClusterGroup& Group : Clusters)
	{
		if (Group.ClusterId == ClusterId)
		{
			return &Group;
		}
	}
	return nullptr;
}

const FTcnClusterGroup* FTcnNavWorld::FindClusterById(int32 ClusterId) const
{
	if (ClusterId == INDEX_NONE)
	{
		return nullptr;
	}
	for (const FTcnClusterGroup& Group : Clusters)
	{
		if (Group.ClusterId == ClusterId)
		{
			return &Group;
		}
	}
	return nullptr;
}

// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnNavWorld.h"

static FORCEINLINE double TcnRrDist2D(double Ax, double Ay, double Bx, double By)
{
	const double Dx = Bx - Ax;
	const double Dy = By - Ay;
	return FMath::Sqrt(Dx * Dx + Dy * Dy);
}

void FTcnNavWorld::ClearRetreatReview(FTcnUnitRecord& Unit)
{
	FTcnRetreatReviewState& R = Unit.RetreatReview;
	const bool bWasActive = R.bActive;
	const double ElapsedWait = bWasActive ? FMath::Max(0.0, SimTime - R.Since) : 0.0;
	R.bActive = false;
	R.Phase = ETcnRetreatReviewPhase::Idle;
	R.Since = 0.0;
	R.LastRetargetAt = -999.0;
	R.LastEscapeRetargetAt = -999.0;

	if (bWasActive && Unit.bActive && Units.Num() > 0)
	{
		const ptrdiff_t Offset = &Unit - Units.GetData();
		if (Offset >= 0 && Offset < Units.Num())
		{
			FTcnKernelReviewStateEvent Event;
			Event.UnitHandle = MakeHandle(static_cast<uint32>(Offset));
			Event.bInReview = false;
			Event.WaitSeconds = ElapsedWait;
			PendingReviewEvents.Add(Event);
		}
	}
}

void FTcnNavWorld::RecordCellAndCheckProgress(FTcnUnitRecord& Unit)
{
	const int32 CellIdx = GetCellIdx(Unit.X, Unit.Y);
	if (CellIdx == Unit.LastCellIdx)
	{
		return;
	}

	const bool bWasRecent = Unit.HasRecentCell(CellIdx);
	Unit.LastCellIdx = CellIdx;
	Unit.PushRecentCell(CellIdx);

	if (Unit.RetreatReview.bActive)
	{
		const FTcnRetreatReviewState& R = Unit.RetreatReview;
		const double NetFwd = (Unit.X - R.StartX) * R.FwdX + (Unit.Y - R.StartY) * R.FwdY;
		// 严格遵守 v5 不变量：只有进入新格（非旧格往返）且沿固定主轴真实净前进 >= 0.9 格才解除复核
		if (!bWasRecent && NetFwd >= PathMap.GetCellSize() * TcnConstants::ReviewNetProgressCells)
		{
			ClearRetreatReview(Unit);
			Unit.LocalPath.Reset();
			Unit.LocalPathCost = TNumericLimits<int32>::Max();
			Unit.bIsBypassing = false;
		}
	}
}

bool FTcnNavWorld::HasMovingFrontOrSideCooperator(uint32 SelfIndex, double FwdX, double FwdY) const
{
	const FTcnUnitRecord& Self = Units[SelfIndex];
	if (Self.CooperationGroupId == 0u)
	{
		return false;
	}

	const double CheckRadius = Self.CollisionRadius * 2.8 + PathMap.GetCellSize() * 2.2;
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		if (static_cast<uint32>(Index) == SelfIndex)
		{
			continue;
		}
		const FTcnUnitRecord& Other = Units[Index];
		if (!Other.bActive || !AreCooperators(Self, Other))
		{
			continue;
		}
		if (Other.bIsEngagedStationary)
		{
			continue;
		}
		const double Spd = FMath::Sqrt(Other.Vx * Other.Vx + Other.Vy * Other.Vy);
		if (Spd < 15.0)
		{
			continue;
		}
		const double Dx = Other.X - Self.X;
		const double Dy = Other.Y - Self.Y;
		const double Dist = FMath::Sqrt(Dx * Dx + Dy * Dy);
		if (Dist > CheckRadius || Dist < 1e-3)
		{
			continue;
		}
		const double Proj = (Dx * FwdX + Dy * FwdY) / Dist;
		if (Proj >= -0.15)
		{
			return true;
		}
	}
	return false;
}

bool FTcnNavWorld::IsPathRetreating(
	const FTcnUnitRecord& Unit,
	const TArray<FTcnWaypoint2D>& Waypoints,
	double FwdX,
	double FwdY) const
{
	if (Waypoints.Num() == 0)
	{
		return false;
	}

	const double Thresh = Tuning.RetreatDotThreshold;
	const double CellSize = PathMap.GetCellSize();

	const FTcnWaypoint2D& Wp0 = Waypoints[0];
	const double Sdx = Wp0.X - Unit.X;
	const double Sdy = Wp0.Y - Unit.Y;
	const double Sdl = FMath::Max(1e-6, FMath::Sqrt(Sdx * Sdx + Sdy * Sdy));
	if ((Sdx / Sdl) * FwdX + (Sdy / Sdl) * FwdY < Thresh)
	{
		return true;
	}

	const int32 CheckCount = FMath::Min(4, Waypoints.Num());
	for (int32 Index = 0; Index < CheckCount; ++Index)
	{
		const FTcnWaypoint2D& Wp = Waypoints[Index];
		const double RelFwd = (Wp.X - Unit.X) * FwdX + (Wp.Y - Unit.Y) * FwdY;
		if (RelFwd < -CellSize * 0.55)
		{
			return true;
		}
		if (Index > 0)
		{
			const FTcnWaypoint2D& Prev = Waypoints[Index - 1];
			const double SegX = Wp.X - Prev.X;
			const double SegY = Wp.Y - Prev.Y;
			const double SegL = FMath::Max(1e-6, FMath::Sqrt(SegX * SegX + SegY * SegY));
			const double SegFwd = (SegX / SegL) * FwdX + (SegY / SegL) * FwdY;
			if (SegFwd < Thresh && RelFwd < -CellSize * 0.2)
			{
				return true;
			}
		}
	}
	return false;
}

FTcnNavWorld::FTcnRetreatDecision FTcnNavWorld::EvaluateRetreatReview(
	uint32 UnitIndex,
	double GoalX,
	double GoalY,
	const FTcnLocalPathResult* CandidateRes)
{
	FTcnRetreatDecision Decision;
	FTcnUnitRecord& Unit = Units[UnitIndex];
	FTcnRetreatReviewState& R = Unit.RetreatReview;

	const double MinWait = Tuning.MinWait;
	const double MaxWait = FMath::Max(MinWait, Tuning.MaxWait);

	if (MinWait <= 0.0)
	{
		ClearRetreatReview(Unit);
		Decision.bAllowRetreat = true;
		return Decision;
	}

	if (!R.bActive)
	{
		const double Gdx = GoalX - Unit.X;
		const double Gdy = GoalY - Unit.Y;
		const double Glen = FMath::Max(1e-6, FMath::Sqrt(Gdx * Gdx + Gdy * Gdy));
		R.bActive = true;
		R.Phase = ETcnRetreatReviewPhase::Waiting;
		R.Since = SimTime;
		R.StartX = Unit.X;

		FTcnKernelReviewStateEvent EnterEvent;
		EnterEvent.UnitHandle = MakeHandle(UnitIndex);
		EnterEvent.bInReview = true;
		EnterEvent.WaitSeconds = 0.0;
		PendingReviewEvents.Add(EnterEvent);
		R.StartY = Unit.Y;
		R.FwdX = Gdx / Glen;
		R.FwdY = Gdy / Glen;
		R.LastRetargetAt = -999.0;
		R.LastEscapeRetargetAt = -999.0;
		++Diagnostics.RetreatReviewTriggers;
	}

	// 1. 机会优先：如果当前局部搜索已经给出非后退（前向/侧向）路径，立刻采用
	if (CandidateRes && CandidateRes->Waypoints.Num() > 0)
	{
		if (!IsPathRetreating(Unit, CandidateRes->Waypoints, R.FwdX, R.FwdY))
		{
			Decision.bAllowRetreat = true;
			Decision.bNonRetreatStep = true;
			return Decision;
		}
	}

	const double Elapsed = SimTime - R.Since;

	// 2. 双阶段等待窗口判定
	if (Elapsed < MinWait)
	{
		R.Phase = ETcnRetreatReviewPhase::Waiting;
		Unit.Vx = 0.0;
		Unit.Vy = 0.0;
		return Decision;
	}

	const bool bFrontMoving = HasMovingFrontOrSideCooperator(UnitIndex, R.FwdX, R.FwdY);
	if (Elapsed < MaxWait && bFrontMoving)
	{
		R.Phase = ETcnRetreatReviewPhase::Extended;
		Unit.Vx = 0.0;
		Unit.Vy = 0.0;
		return Decision;
	}

	// 3. 窗口到期或前侧全为站桩硬阻挡 -> 放行必要后退（超时逃脱换目标由 EvaluateRetargetCandidates 独立触发）
	R.Phase = ETcnRetreatReviewPhase::Allowed;
	Decision.bAllowRetreat = true;
	return Decision;
}

bool FTcnNavWorld::AcceptOrReviewLocalPath(
	uint32 UnitIndex,
	double GoalX,
	double GoalY,
	const FTcnLocalPathResult& Res)
{
	FTcnUnitRecord& Unit = Units[UnitIndex];
	double FwdX = 1.0;
	double FwdY = 0.0;
	if (Unit.RetreatReview.bActive)
	{
		FwdX = Unit.RetreatReview.FwdX;
		FwdY = Unit.RetreatReview.FwdY;
	}
	else
	{
		const double Gdx = GoalX - Unit.X;
		const double Gdy = GoalY - Unit.Y;
		const double Glen = FMath::Max(1e-6, FMath::Sqrt(Gdx * Gdx + Gdy * Gdy));
		FwdX = Gdx / Glen;
		FwdY = Gdy / Glen;
	}

	const bool bIsRetreatStep = IsPathRetreating(Unit, Res.Waypoints, FwdX, FwdY);
	if (bIsRetreatStep)
	{
		if (!Unit.RetreatReview.bActive || Unit.RetreatReview.Phase != ETcnRetreatReviewPhase::Allowed)
		{
			const FTcnRetreatDecision Rev = EvaluateRetreatReview(UnitIndex, GoalX, GoalY, &Res);
			if (!Rev.bAllowRetreat)
			{
				return false;
			}
		}
	}

	Unit.LocalPath = Res.Waypoints;
	Unit.LocalPathCost = Res.TotalCost;
	return true;
}

FTcnRetargetResult FTcnNavWorld::EvaluateRetargetCandidates(const FTcnRetargetRequest& Request)
{
	FTcnRetargetResult Result;
	FTcnUnitRecord* Self = FindUnit(Request.SelfHandle);
	if (!Self || Self->ForcedMotion.bActive)
	{
		return Result;
	}

	const double EngageRange = (Request.EngageRange >= 0.0) ? Request.EngageRange : Self->EngageRange;
	const double AcquireRange = FMath::Max(Request.AcquireRange, 900.0);
	const FTcnUnitHandle CurrentTarget = Self->TargetHandle;

	// 收集有效且非自身的候选列表
	struct FCandEntry
	{
		FTcnUnitHandle Handle;
		uint32 UnitIndex = 0u;
		double Dist = 0.0;
	};
	TArray<FCandEntry> ValidCandidates;
	ValidCandidates.Reserve(Request.CandidateHandles.Num());
	bool bCurrentInCandidates = false;

	for (const FTcnUnitHandle& CandHandle : Request.CandidateHandles)
	{
		if (CandHandle == Request.SelfHandle)
		{
			continue;
		}
		const FTcnUnitRecord* Cand = FindUnit(CandHandle);
		if (!Cand)
		{
			continue;
		}
		if (CandHandle == CurrentTarget)
		{
			bCurrentInCandidates = true;
		}
		const double Dist = TcnRrDist2D(Self->X, Self->Y, Cand->X, Cand->Y);
		ValidCandidates.Add(FCandEntry{ CandHandle, CandHandle.Index, Dist });
	}

	if (ValidCandidates.Num() == 0)
	{
		return Result;
	}

	// 阶段 1：边缘到边缘射程内保持 / 即时抢占
	if (bCurrentInCandidates)
	{
		if (const FTcnUnitRecord* CurTargetRec = FindUnit(CurrentTarget))
		{
			if (IsInEngageRangeInternal(*Self, *CurTargetRec, EngageRange))
			{
				Result.SelectedHandle = CurrentTarget;
				Result.Stage = ETcnRetargetStage::InRangeRetainOrPreempt;
				Result.bChanged = false;
				Result.bInEngageRange = true;
				return Result;
			}
		}
	}

	FTcnUnitHandle BestInRangeHandle;
	double BestInRangeDist = TNumericLimits<double>::Max();
	for (const FCandEntry& Entry : ValidCandidates)
	{
		const FTcnUnitRecord& Cand = Units[Entry.UnitIndex];
		if (!IsInEngageRangeInternal(*Self, Cand, EngageRange))
		{
			continue;
		}
		if (Entry.Dist < BestInRangeDist)
		{
			BestInRangeDist = Entry.Dist;
			BestInRangeHandle = Entry.Handle;
		}
	}

	if (BestInRangeHandle.IsValid())
	{
		const bool bChanged = (BestInRangeHandle != CurrentTarget);
		SetUnitTarget(Request.SelfHandle, BestInRangeHandle);
		Result.SelectedHandle = BestInRangeHandle;
		Result.Stage = ETcnRetargetStage::InRangeRetainOrPreempt;
		Result.bChanged = bChanged;
		Result.bInEngageRange = true;
		return Result;
	}

	// 若当前无目标，在 AcquireRange 内选择最近候选作为默认追击目标
	if (!FindUnit(CurrentTarget) && Self->OrderType != ETcnOrderType::Hold)
	{
		ValidCandidates.Sort([](const FCandEntry& A, const FCandEntry& B)
		{
			if (FMath::Abs(A.Dist - B.Dist) > 1e-6)
			{
				return A.Dist < B.Dist;
			}
			return A.UnitIndex < B.UnitIndex;
		});
		if (ValidCandidates[0].Dist <= AcquireRange)
		{
			SetUnitTarget(Request.SelfHandle, ValidCandidates[0].Handle);
			Result.SelectedHandle = ValidCandidates[0].Handle;
			Result.Stage = ETcnRetargetStage::InRangeRetainOrPreempt;
			Result.bChanged = true;
			Result.bInEngageRange = false;
			return Result;
		}
	}

	// 阶段 2 / 阶段 3：后退前复核期间的实达换目标与独立超时逃脱换目标
	FTcnRetreatReviewState& R = Self->RetreatReview;
	if (!R.bActive || !Pathfinder.HasLocalBudget())
	{
		Result.SelectedHandle = CurrentTarget;
		return Result;
	}

	const bool bCanWaitRetarget = (R.Phase == ETcnRetreatReviewPhase::Waiting || R.Phase == ETcnRetreatReviewPhase::Extended)
		&& (SimTime - R.LastRetargetAt >= Tuning.RetargetInterval);
	const bool bCanEscapeRetarget = (R.Phase == ETcnRetreatReviewPhase::Allowed)
		&& (SimTime - R.LastEscapeRetargetAt >= Tuning.EscapeRetargetInterval);

	if (!bCanWaitRetarget && !bCanEscapeRetarget)
	{
		Result.SelectedHandle = CurrentTarget;
		return Result;
	}

	const bool bForbidRetreat = bCanWaitRetarget;
	if (bCanWaitRetarget)
	{
		R.LastRetargetAt = SimTime;
	}
	else
	{
		R.LastEscapeRetargetAt = SimTime;
	}

	TArray<FCandEntry> ScanList;
	ScanList.Reserve(ValidCandidates.Num());
	for (const FCandEntry& Entry : ValidCandidates)
	{
		if (Entry.Handle == CurrentTarget || Entry.Dist > AcquireRange)
		{
			continue;
		}
		ScanList.Add(Entry);
	}
	ScanList.Sort([](const FCandEntry& A, const FCandEntry& B)
	{
		if (FMath::Abs(A.Dist - B.Dist) > 1e-6)
		{
			return A.Dist < B.Dist;
		}
		return A.UnitIndex < B.UnitIndex;
	});

	const int32 ScanLimit = FMath::Min(6, ScanList.Num());
	for (int32 Index = 0; Index < ScanLimit; ++Index)
	{
		const FCandEntry& Entry = ScanList[Index];
		const FTcnUnitRecord& Cand = Units[Entry.UnitIndex];
		const FTcnLocalGoalSpec LocalGoal = ComputeLocalAStarGoal(*Self, Cand.X, Cand.Y, Cand.FootprintId);

		FTcnLocalPathQuery Query;
		Query.UnitX = Self->X;
		Query.UnitY = Self->Y;
		Query.CollisionRadius = Self->CollisionRadius;
		Query.SelfFootprintId = Self->FootprintId;
		Query.TargetFootprintId = LocalGoal.TargetFootprintId;
		Query.GoalX = LocalGoal.X;
		Query.GoalY = LocalGoal.Y;
		Query.Budget = FMath::Min(LocalGoal.Budget, 96);
		Query.BypassSide = Self->BypassSide;
		Query.Tuning = Tuning;
		Query.bHasForwardVec = true;
		Query.ForwardX = R.FwdX;
		Query.ForwardY = R.FwdY;
		Query.bForbidRetreat = bForbidRetreat;
		Query.RecentCells = Self->RecentCells;
		Query.RecentCellCount = Self->RecentCellCount;

		const FTcnLocalPathResult PathRes = Pathfinder.FindLocalPath(Query);
		++Diagnostics.LocalAStarCalls;

		if (PathRes.Waypoints.Num() > 0 && (PathRes.bReached || !bForbidRetreat))
		{
			const bool bRetreating = IsPathRetreating(*Self, PathRes.Waypoints, R.FwdX, R.FwdY);
			if (!bForbidRetreat || !bRetreating)
			{
				SetUnitTarget(Request.SelfHandle, Entry.Handle);
				Self->LocalPath = PathRes.Waypoints;
				Self->LocalPathCost = PathRes.TotalCost;
				Self->bIsBypassing = true;

				const FTcnWaypoint2D& Wp = Self->LocalPath[0];
				const double Dx = Wp.X - Self->X;
				const double Dy = Wp.Y - Self->Y;
				const double Dist = FMath::Max(1e-6, FMath::Sqrt(Dx * Dx + Dy * Dy));
				Self->TargetFacing = FMath::Atan2(Dy, Dx);
				Self->Vx = (Dx / Dist) * Self->MoveSpeed;
				Self->Vy = (Dy / Dist) * Self->MoveSpeed;

				if (!bForbidRetreat)
				{
					++Diagnostics.EscapeRetargetTriggers;
				}

				Result.SelectedHandle = Entry.Handle;
				Result.Stage = bForbidRetreat ? ETcnRetargetStage::ForwardLateralReachable : ETcnRetargetStage::EscapeUnconstrained;
				Result.bChanged = true;
				Result.bInEngageRange = false;
				return Result;
			}
		}
	}

	Result.SelectedHandle = CurrentTarget;
	return Result;
}

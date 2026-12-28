// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnNavWorld.h"

static FORCEINLINE double TcnMoveNormalizeAngle(double Angle)
{
	// 外部可直接设置逻辑朝向，大角度逐圈相减可能失去精度并导致死循环。
	if (FMath::Abs(Angle) > UE_DOUBLE_TWO_PI)
	{
		Angle = FMath::Fmod(Angle, UE_DOUBLE_TWO_PI);
	}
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

static FORCEINLINE double TcnMoveDist2D(double Ax, double Ay, double Bx, double By)
{
	const double Dx = Bx - Ax;
	const double Dy = By - Ay;
	return FMath::Sqrt(Dx * Dx + Dy * Dy);
}

void FTcnNavWorld::StepFixedFrame()
{
	++FrameCount;
	SimTime += TcnConstants::LogicDt;
	Pathfinder.ResetFrameBudget();

	// 阶段 1：集群速度同步与动态墙体生命周期
	UpdateClusters();
	UpdateDynamicWalls();

	// 阶段 2：确定性 Fisher-Yates 洗牌（消除先注册单位的帧序偏袒）
	ShuffledActiveIndices.Reset();
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		if (Units[Index].bActive)
		{
			ShuffledActiveIndices.Add(static_cast<uint32>(Index));
		}
	}
	for (int32 I = ShuffledActiveIndices.Num() - 1; I > 0; --I)
	{
		const int32 J = Rng.NextInt(I + 1);
		Swap(ShuffledActiveIndices[I], ShuffledActiveIndices[J]);
	}

	// 阶段 3 & 4：强制位移推进 / 常规导航与局部 A*
	for (uint32 UnitIndex : ShuffledActiveIndices)
	{
		FTcnUnitRecord& Unit = Units[UnitIndex];
		if (!Unit.bActive)
		{
			continue;
		}
		if (Unit.LocalRepathCooldown > 0)
		{
			--Unit.LocalRepathCooldown;
		}
		if (Unit.BypassLockFrames > 0)
		{
			--Unit.BypassLockFrames;
			if (Unit.BypassLockFrames == 0)
			{
				Unit.BypassSide = 0;
			}
		}

		if (Unit.ForcedMotion.bActive)
		{
			StepForcedMotion(UnitIndex);
			continue;
		}

		UpdateUnitNav(UnitIndex);
	}

	// 阶段 5：转向插值 + 奇偶帧交替优先级分离力 + 连续步进与余时消费 + 进度记录
	const uint32 Parity = static_cast<uint32>(FrameCount & 1);
	for (uint32 UnitIndex : ShuffledActiveIndices)
	{
		FTcnUnitRecord& Unit = Units[UnitIndex];
		if (!Unit.bActive || Unit.ForcedMotion.bActive)
		{
			continue;
		}
		UpdateUnitTurn(Unit);
		if ((UnitIndex & 1u) == Parity)
		{
			UpdateUnitSeparation(UnitIndex);
		}
		ApplyMoveAndSeparation(UnitIndex);
		if (Config.bEnableStalledPathRecovery && Unit.StallBlocker.IsValid())
		{
			// 只认连续的真实停滞。被动挤压、礼让、复核、接敌和阻挡者离开都会中断观察。
			const FTcnUnitRecord* Blocker = FindUnit(Unit.StallBlocker);
			const bool bStalled = Blocker && !Blocker->ForcedMotion.bActive && Blocker->IsStationary() &&
				Unit.IsStationary() && Unit.StallTarget == Unit.TargetHandle &&
				Unit.bIsBypassing && !Unit.bHoldPosition && !Unit.bIsEngagedStationary && Unit.MoveSpeed > 0.0 &&
				Unit.StallCenter.Equals(FVector2D(Unit.X, Unit.Y), TcnConstants::EpsilonDeadzone) &&
				Unit.StallBlockerCenter.Equals(FVector2D(Blocker->X, Blocker->Y), TcnConstants::EpsilonDeadzone);
			if (bStalled)
			{
				Unit.StuckFrames = FMath::Min(Unit.StuckFrames + 1, 2 * TcnConstants::LogicHz);
			}
			else
			{
				Unit.StallBlocker.Reset();
				Unit.StuckFrames = 0;
			}
		}
		RecordCellAndCheckProgress(Unit);
	}

	// 阶段 6：红线与运行诊断统计
	if (!ReservedLandings.IsEmpty())
	{
		ReleaseInvalidLandings();
	}
	UpdateDiagnostics();
}

void FTcnNavWorld::UpdateClusters()
{
	for (int32 Index = Clusters.Num() - 1; Index >= 0; --Index)
	{
		FTcnClusterGroup& Group = Clusters[Index];
		Group.EffectiveSpeed = Group.NextFrameMinSpeed;
		Group.bHasEffectiveSpeed = Group.bHasNextFrameMinSpeed;
		Group.NextFrameMinSpeed = TNumericLimits<double>::Max();
		Group.bHasNextFrameMinSpeed = false;
		Group.MaxRadius = 0.0;

		int32 AliveMoving = 0;
		for (const FTcnUnitHandle& Handle : Group.Members)
		{
			const FTcnUnitRecord* Unit = FindUnit(Handle);
			if (!Unit || Unit->ClusterId != Group.ClusterId)
			{
				continue;
			}
			if (Unit->OrderType == ETcnOrderType::MoveToPoint || Unit->OrderType == ETcnOrderType::PursueTarget)
			{
				if (Unit->MoveSpeed < Group.NextFrameMinSpeed)
				{
					Group.NextFrameMinSpeed = Unit->MoveSpeed;
					Group.bHasNextFrameMinSpeed = true;
				}
				if (Unit->CollisionRadius > Group.MaxRadius)
				{
					Group.MaxRadius = Unit->CollisionRadius;
				}
				++AliveMoving;
			}
		}

		if (AliveMoving <= 1)
		{
			Group.bHasEffectiveSpeed = false;
		}
		if (AliveMoving == 0)
		{
			Clusters.RemoveAt(Index, 1, EAllowShrinking::No);
		}
	}
}

void FTcnNavWorld::UpdateUnitNav(uint32 UnitIndex)
{
	FTcnUnitRecord& Unit = Units[UnitIndex];
	Unit.bIsEngagedStationary = false;

	// 清理失效目标并立即作废过期路径缓存
	if (Unit.TargetHandle.IsValid() && !FindUnit(Unit.TargetHandle))
	{
		Unit.TargetHandle = FTcnUnitHandle::Invalid();
		Unit.MacroPath.Reset();
		Unit.LocalPath.Reset();
		Unit.LocalPathCost = TNumericLimits<int32>::Max();
		Unit.bIsBypassing = false;
		Unit.BypassSide = 0;
		Unit.BypassLockFrames = 0;
		Unit.LastObservedBypassSide = 0;
		Unit.NavFlags = TcnNavFlags::None;
		if (Unit.OrderType == ETcnOrderType::PursueTarget)
		{
			Unit.OrderType = ETcnOrderType::MoveToPoint;
		}
	}

	// 1. 进入边缘射程 -> 停步并关闭后退复核
	if (const FTcnUnitRecord* Target = FindUnit(Unit.TargetHandle))
	{
		if (IsInEngageRangeInternal(Unit, *Target))
		{
			Unit.Vx = 0.0;
			Unit.Vy = 0.0;
			Unit.YieldFrames = 0;
			Unit.LocalPath.Reset();
			Unit.LocalPathCost = TNumericLimits<int32>::Max();
			Unit.bIsBypassing = false;
			Unit.BypassSide = 0;
			Unit.BypassLockFrames = 0;
			Unit.LastObservedBypassSide = 0;
			Unit.bIsEngagedStationary = true;
			ClearRetreatReview(Unit);
			Unit.TargetFacing = FMath::Atan2(Target->Y - Unit.Y, Target->X - Unit.X);
			return;
		}
	}

	// 2. 零速硬门禁 / Hold / 无指令
	if (Unit.MoveSpeed <= 0.0
		|| Unit.bHoldPosition
		|| Unit.OrderType == ETcnOrderType::Hold
		|| (Unit.OrderType == ETcnOrderType::None && !Unit.TargetHandle.IsValid()))
	{
		Unit.Vx = 0.0;
		Unit.Vy = 0.0;
		return;
	}

	// 3. 确定当前移动目标
	double GoalX = Unit.GoalX;
	double GoalY = Unit.GoalY;
	uint32 TargetUnitIndex = MAX_uint32;
	if (Unit.OrderType == ETcnOrderType::PursueTarget)
	{
		if (const FTcnUnitRecord* Target = FindUnit(Unit.TargetHandle))
		{
			// 体型较小的追击目标可以更靠近边界。
			const FVector2D Goal = PathMap.ClampCircleCenter(FVector2D(Target->X, Target->Y), Unit.CollisionRadius);
			GoalX = Goal.X;
			GoalY = Goal.Y;
			TargetUnitIndex = Unit.TargetHandle.Index;
		}
	}

	StepCLrPath(UnitIndex, GoalX, GoalY, TargetUnitIndex);
}

void FTcnNavWorld::StepCLrPath(uint32 UnitIndex, double GoalX, double GoalY, uint32 TargetUnitIndex)
{
	FTcnUnitRecord& Unit = Units[UnitIndex];
	const double CellSize = PathMap.GetCellSize();
	const int32 TargetFootprintId = (TargetUnitIndex != MAX_uint32 && Units.IsValidIndex(static_cast<int32>(TargetUnitIndex)))
		? Units[TargetUnitIndex].FootprintId
		: INDEX_NONE;

	if (Unit.YieldFrames > 0)
	{
		--Unit.YieldFrames;
		Unit.Vx = 0.0;
		Unit.Vy = 0.0;
		return;
	}

	const double DistGoal = TcnMoveDist2D(Unit.X, Unit.Y, GoalX, GoalY);
	if (TargetUnitIndex == MAX_uint32 && DistGoal <= 24.0)
	{
		Unit.Vx = 0.0;
		Unit.Vy = 0.0;
		Unit.LocalPath.Reset();
		Unit.MacroPath.Reset();
		Unit.NavFlags = TcnNavFlags::Arrived;
		Unit.OrderType = ETcnOrderType::None;
		Unit.bIsBypassing = false;
		Unit.BypassSide = 0;
		Unit.BypassLockFrames = 0;
		Unit.LastObservedBypassSide = 0;
		ClearRetreatReview(Unit);
		return;
	}

	// 宏观路径有效性校验与过期清理
	if (Unit.MacroPath.Num() > 0)
	{
		const FTcnWaypoint2D& LastMp = Unit.MacroPath.Last();
		if (TcnMoveDist2D(LastMp.X, LastMp.Y, GoalX, GoalY) > 160.0)
		{
			Unit.MacroPath.Reset();
		}
	}

	double SteerGoalX = GoalX;
	double SteerGoalY = GoalY;
	if (TargetUnitIndex == MAX_uint32 || DistGoal > 360.0 || Unit.MacroPath.Num() > 0)
	{
		if (Unit.MacroPath.Num() == 0 && DistGoal > 360.0)
		{
			Pathfinder.FindMacroPath(Unit.X, Unit.Y, GoalX, GoalY, Unit.MacroPath);
			++Diagnostics.MacroAStarCalls;
		}
		while (Unit.MacroPath.Num() > 1)
		{
			const FTcnWaypoint2D& P0 = Unit.MacroPath[0];
			const FTcnWaypoint2D& P1 = Unit.MacroPath[1];
			if (TcnMoveDist2D(Unit.X, Unit.Y, P0.X, P0.Y) < 64.0)
			{
				Unit.MacroPath.RemoveAt(0, 1, EAllowShrinking::No);
				continue;
			}
			const double SegLen = TcnMoveDist2D(P0.X, P0.Y, P1.X, P1.Y);
			const double DotPassed = (Unit.X - P0.X) * (P1.X - P0.X) + (Unit.Y - P0.Y) * (P1.Y - P0.Y);
			if (DotPassed > 0.0 && TcnMoveDist2D(Unit.X, Unit.Y, P1.X, P1.Y) <= SegLen + 24.0)
			{
				Unit.MacroPath.RemoveAt(0, 1, EAllowShrinking::No);
				continue;
			}
			break;
		}
		if (Unit.MacroPath.Num() > 0)
		{
			if (Unit.MacroPath.Num() == 1 && TcnMoveDist2D(Unit.X, Unit.Y, GoalX, GoalY) < 160.0)
			{
				Unit.MacroPath.Reset();
			}
			else
			{
				SteerGoalX = Unit.MacroPath[0].X;
				SteerGoalY = Unit.MacroPath[0].Y;
			}
		}
	}

	// 清理已走过的局部路点
	while (Unit.LocalPath.Num() > 0 && TcnMoveDist2D(Unit.X, Unit.Y, Unit.LocalPath[0].X, Unit.LocalPath[0].Y) < 26.0)
	{
		Unit.LocalPath.RemoveAt(0, 1, EAllowShrinking::No);
	}
	if (Unit.LocalPath.Num() == 0 && Unit.bIsBypassing)
	{
		const double Tdx = SteerGoalX - Unit.X;
		const double Tdy = SteerGoalY - Unit.Y;
		const double Td = FMath::Max(1e-6, FMath::Sqrt(Tdx * Tdx + Tdy * Tdy));
		bool bStaticBlocked = false;
		PathMap.SweepCollectBlockers(
			Unit.X + (Tdx / Td) * CellSize * 0.75,
			Unit.Y + (Tdy / Td) * CellSize * 0.75,
			Unit.CollisionRadius,
			UnitIndex,
			TargetUnitIndex,
			ScratchBlockers,
			bStaticBlocked);
		bool bHasStationary = false;
		for (uint32 BIdx : ScratchBlockers)
		{
			if (Units[BIdx].IsStationary())
			{
				bHasStationary = true;
				break;
			}
		}
		if (!bStaticBlocked && !bHasStationary)
		{
			Unit.bIsBypassing = false;
			Unit.LastObservedBypassSide = 0;
		}
	}

	double EffSpeed = Unit.MoveSpeed;
	if (const FTcnClusterGroup* Group = FindClusterById(Unit.ClusterId))
	{
		if ((TargetUnitIndex == MAX_uint32 || DistGoal > 300.0) && Group->bHasEffectiveSpeed)
		{
			EffSpeed = FMath::Min(EffSpeed, Group->EffectiveSpeed);
		}
	}

	// 若正在复核等待中，每帧优先机会探测
	if (Unit.IsRetreatWaiting())
	{
		const double Tdx = SteerGoalX - Unit.X;
		const double Tdy = SteerGoalY - Unit.Y;
		const double Td = FMath::Max(1e-6, FMath::Sqrt(Tdx * Tdx + Tdy * Tdy));
		bool bDirectStatic = false;
		PathMap.SweepCollectBlockers(
			Unit.X + (Tdx / Td) * CellSize * 0.75,
			Unit.Y + (Tdy / Td) * CellSize * 0.75,
			Unit.CollisionRadius,
			UnitIndex,
			TargetUnitIndex,
			ScratchBlockers,
			bDirectStatic);
		bool bDirectStationary = false;
		for (uint32 BIdx : ScratchBlockers)
		{
			if (Units[BIdx].IsStationary())
			{
				bDirectStationary = true;
				break;
			}
		}
		if (!bDirectStatic && !bDirectStationary)
		{
			// 前方直接通了，机会优先立即前进并清空旧绕行路径防止回头追旧航点
			Unit.LocalPath.Reset();
			Unit.LocalPathCost = TNumericLimits<int32>::Max();
			Unit.bIsBypassing = false;
			Unit.LastObservedBypassSide = 0;
			Unit.TargetFacing = FMath::Atan2(Tdy, Tdx);
			Unit.Vx = (Tdx / Td) * EffSpeed;
			Unit.Vy = (Tdy / Td) * EffSpeed;
			return;
		}

		FTcnLocalPathResult ProbeRes;
		bool bHasProbe = false;
		if (Pathfinder.HasLocalBudget() && Unit.LocalRepathCooldown <= 0)
		{
			const FTcnLocalGoalSpec Lg = ComputeLocalAStarGoal(Unit, SteerGoalX, SteerGoalY, TargetFootprintId);
			FTcnLocalPathQuery Query;
			Query.UnitX = Unit.X;
			Query.UnitY = Unit.Y;
			Query.CollisionRadius = Unit.CollisionRadius;
			Query.SelfFootprintId = Unit.FootprintId;
			Query.TargetFootprintId = Lg.TargetFootprintId;
			Query.GoalX = Lg.X;
			Query.GoalY = Lg.Y;
			Query.Budget = Lg.Budget;
			Query.BypassSide = Unit.BypassSide;
			Query.Tuning = Tuning;
			Query.bHasForwardVec = true;
			Query.ForwardX = Unit.RetreatReview.FwdX;
			Query.ForwardY = Unit.RetreatReview.FwdY;
			Query.bForbidRetreat = true;
			Query.RecentCells = Unit.RecentCells;
			Query.RecentCellCount = Unit.RecentCellCount;

			ProbeRes = Pathfinder.FindLocalPath(Query);
			++Diagnostics.LocalAStarCalls;
			Unit.LocalRepathCooldown = 6;
			bHasProbe = true;
		}

		const FTcnRetreatDecision Rev = EvaluateRetreatReview(UnitIndex, SteerGoalX, SteerGoalY, bHasProbe ? &ProbeRes : nullptr);
		if (Rev.bNonRetreatStep && bHasProbe && ProbeRes.Waypoints.Num() > 0)
		{
			Unit.LocalPath = MoveTemp(ProbeRes.Waypoints);
			Unit.LocalPathCost = ProbeRes.TotalCost;
			Unit.bIsBypassing = true;
			const FTcnWaypoint2D& Nwp = Unit.LocalPath[0];
			const double Ndx = Nwp.X - Unit.X;
			const double Ndy = Nwp.Y - Unit.Y;
			const double Nd = FMath::Max(1e-6, FMath::Sqrt(Ndx * Ndx + Ndy * Ndy));
			Unit.TargetFacing = FMath::Atan2(Ndy, Ndx);
			Unit.Vx = (Ndx / Nd) * EffSpeed;
			Unit.Vy = (Ndy / Nd) * EffSpeed;
			return;
		}
		if (!Rev.bAllowRetreat)
		{
			return;
		}
	}

	// 确定下一帧前进方向点
	double WpX = SteerGoalX;
	double WpY = SteerGoalY;
	if (Unit.LocalPath.Num() > 0)
	{
		WpX = Unit.LocalPath[0].X;
		WpY = Unit.LocalPath[0].Y;
	}
	else if (Unit.bIsBypassing && Unit.LocalRepathCooldown <= 0 && Pathfinder.HasLocalBudget())
	{
		const FTcnLocalGoalSpec Lg = ComputeLocalAStarGoal(Unit, SteerGoalX, SteerGoalY, TargetFootprintId);
		FTcnLocalPathQuery Query;
		Query.UnitX = Unit.X;
		Query.UnitY = Unit.Y;
		Query.CollisionRadius = Unit.CollisionRadius;
		Query.SelfFootprintId = Unit.FootprintId;
		Query.TargetFootprintId = Lg.TargetFootprintId;
		Query.GoalX = Lg.X;
		Query.GoalY = Lg.Y;
		Query.Budget = Lg.Budget;
		Query.BypassSide = Unit.BypassSide;
		Query.Tuning = Tuning;
		Query.bHasForwardVec = Unit.RetreatReview.bActive;
		Query.ForwardX = Unit.RetreatReview.FwdX;
		Query.ForwardY = Unit.RetreatReview.FwdY;
		Query.bForbidRetreat = false;
		Query.RecentCells = Unit.RecentCells;
		Query.RecentCellCount = Unit.RecentCellCount;

		FTcnLocalPathResult Res = Pathfinder.FindLocalPath(Query);
		++Diagnostics.LocalAStarCalls;
		if (Config.bEnableStalledPathRecovery)
		{
			TryRecoverStalledPath(UnitIndex, TargetUnitIndex, Query, Res);
		}
		if (Res.bPartial)
		{
			Unit.NavFlags |= TcnNavFlags::Partial;
		}
		else
		{
			Unit.NavFlags &= ~TcnNavFlags::Partial;
		}

		if (Res.Waypoints.Num() > 0)
		{
			if (!AcceptOrReviewLocalPath(UnitIndex, SteerGoalX, SteerGoalY, Res))
			{
				return;
			}
			WpX = Unit.LocalPath[0].X;
			WpY = Unit.LocalPath[0].Y;
		}
		else
		{
			const FTcnRetreatDecision Rev = EvaluateRetreatReview(UnitIndex, SteerGoalX, SteerGoalY, nullptr);
			if (!Rev.bAllowRetreat)
			{
				return;
			}
			Unit.bIsBypassing = false;
		}
		Unit.LocalRepathCooldown = 10;
	}

	const double Dx = WpX - Unit.X;
	const double Dy = WpY - Unit.Y;
	const double Dist = FMath::Sqrt(Dx * Dx + Dy * Dy);
	if (Dist < 1e-3)
	{
		Unit.Vx = 0.0;
		Unit.Vy = 0.0;
		return;
	}
	const double DirX = Dx / Dist;
	const double DirY = Dy / Dist;
	Unit.TargetFacing = FMath::Atan2(DirY, DirX);

	// 步进前扫掠
	const double LookAhead = FMath::Max(EffSpeed * TcnConstants::LogicDt * 2.0, CellSize * 0.68);
	const double ProbeX = Unit.X + DirX * LookAhead;
	const double ProbeY = Unit.Y + DirY * LookAhead;
	bool bSweepStatic = false;
	PathMap.SweepCollectBlockers(
		ProbeX,
		ProbeY,
		Unit.CollisionRadius,
		UnitIndex,
		TargetUnitIndex,
		ScratchBlockers,
		bSweepStatic);

	if (bSweepStatic || ScratchBlockers.Num() > 0)
	{
		const FTcnSweepHitDecision HitRes = HandleSweepHits(UnitIndex, ScratchBlockers, DirX, DirY);
		if (HitRes.Action == FTcnSweepHitDecision::EAction::Wait)
		{
			Unit.Vx = 0.0;
			Unit.Vy = 0.0;
			return;
		}
		if (HitRes.Action == FTcnSweepHitDecision::EAction::Clear && !bSweepStatic)
		{
			Unit.Vx = DirX * EffSpeed;
			Unit.Vy = DirY * EffSpeed;
			return;
		}
		if (HitRes.Action == FTcnSweepHitDecision::EAction::Follow && !bSweepStatic)
		{
			const double FollowSpd = FMath::Min(EffSpeed, HitRes.FollowSpeed);
			Unit.Vx = DirX * FollowSpd;
			Unit.Vy = DirY * FollowSpd;
			return;
		}

		if (Unit.LocalPath.Num() > 0 && !bSweepStatic && IsNextLocalWaypointClear(UnitIndex, TargetUnitIndex))
		{
			Unit.Vx = DirX * EffSpeed * 0.85;
			Unit.Vy = DirY * EffSpeed * 0.85;
			return;
		}

		if (TargetFootprintId != INDEX_NONE && PathMap.IsNearTarget(Unit.X, Unit.Y, Unit.CollisionRadius, TargetFootprintId))
		{
			Unit.Vx = 0.0;
			Unit.Vy = 0.0;
			Unit.LocalPath.Reset();
			return;
		}

		const TArray<FTcnWaypoint2D> OldPath = Unit.LocalPath;
		const double OldCost = EstimateRemainingLocalCost(Unit);
		const bool bOldClear = (OldPath.Num() > 0) && !bSweepStatic && IsNextLocalWaypointClear(UnitIndex, TargetUnitIndex);

		Unit.LocalPath.Reset();
		Unit.bIsBypassing = true;
		Unit.RetryCount = FMath::Max(1, Unit.RetryCount - 1);

		ScratchStationaryBlockers.Reset();
		for (uint32 BIdx : ScratchBlockers)
		{
			if (Units[BIdx].IsStationary())
			{
				ScratchStationaryBlockers.Add(BIdx);
			}
		}

		const TArray<uint32>& SideRefBlockers = (ScratchStationaryBlockers.Num() > 0) ? ScratchStationaryBlockers : ScratchBlockers;
		const int32 Side = ChooseBypassSide(UnitIndex, SteerGoalX, SteerGoalY, SideRefBlockers);

		if (Pathfinder.HasLocalBudget() && Unit.LocalRepathCooldown <= 0)
		{
			const FTcnLocalGoalSpec Lg = ComputeLocalAStarGoal(Unit, SteerGoalX, SteerGoalY, TargetFootprintId);
			FTcnLocalPathQuery Query;
			Query.UnitX = Unit.X;
			Query.UnitY = Unit.Y;
			Query.CollisionRadius = Unit.CollisionRadius;
			Query.SelfFootprintId = Unit.FootprintId;
			Query.TargetFootprintId = Lg.TargetFootprintId;
			Query.GoalX = Lg.X;
			Query.GoalY = Lg.Y;
			Query.Budget = Lg.Budget;
			Query.BypassSide = Side;
			Query.Tuning = Tuning;
			Query.bHasForwardVec = Unit.RetreatReview.bActive;
			Query.ForwardX = Unit.RetreatReview.FwdX;
			Query.ForwardY = Unit.RetreatReview.FwdY;
			Query.bForbidRetreat = false;
			Query.RecentCells = Unit.RecentCells;
			Query.RecentCellCount = Unit.RecentCellCount;

			FTcnLocalPathResult Res = Pathfinder.FindLocalPath(Query);
			++Diagnostics.LocalAStarCalls;

			if (Res.Waypoints.Num() == 0 && Side != 0)
			{
				Unit.BypassSide = -Side;
				Unit.BypassLockFrames = FMath::Max(1, Tuning.BypassLockFrames);
				if (Unit.LastObservedBypassSide != 0 && Unit.LastObservedBypassSide != Unit.BypassSide)
				{
					++Diagnostics.BypassSideFlipCount;
				}
				Unit.LastObservedBypassSide = Unit.BypassSide;
				Query.BypassSide = Unit.BypassSide;
				Res = Pathfinder.FindLocalPath(Query);
				++Diagnostics.LocalAStarCalls;
			}

			if (Res.bPartial)
			{
				Unit.NavFlags |= TcnNavFlags::Partial;
			}
			else
			{
				Unit.NavFlags &= ~TcnNavFlags::Partial;
			}
			Unit.LocalRepathCooldown = 10;

			if (Res.Waypoints.Num() > 0)
			{
				if (bOldClear && static_cast<double>(Res.TotalCost) + Tuning.PathSwitchMargin * 15.0 >= OldCost)
				{
					Unit.LocalPath = OldPath;
				}
				else
				{
					if (!AcceptOrReviewLocalPath(UnitIndex, SteerGoalX, SteerGoalY, Res))
					{
						return;
					}
				}
				const FTcnWaypoint2D& Nwp = Unit.LocalPath[0];
				const double Ndx = Nwp.X - Unit.X;
				const double Ndy = Nwp.Y - Unit.Y;
				const double Nd = FMath::Sqrt(Ndx * Ndx + Ndy * Ndy);
				if (Nd > 1e-3)
				{
					Unit.TargetFacing = FMath::Atan2(Ndy, Ndx);
					Unit.Vx = (Ndx / Nd) * EffSpeed;
					Unit.Vy = (Ndy / Nd) * EffSpeed;
					return;
				}
			}
			else
			{
				if (bSweepStatic)
				{
					TArray<FTcnWaypoint2D> Mp;
					Pathfinder.FindMacroPath(Unit.X, Unit.Y, GoalX, GoalY, Mp);
					++Diagnostics.MacroAStarCalls;
					if (Mp.Num() > 0)
					{
						Unit.MacroPath = MoveTemp(Mp);
						const FTcnWaypoint2D& Mwp = Unit.MacroPath[0];
						const double Mdx = Mwp.X - Unit.X;
						const double Mdy = Mwp.Y - Unit.Y;
						const double Md = FMath::Max(1e-6, FMath::Sqrt(Mdx * Mdx + Mdy * Mdy));
						Unit.TargetFacing = FMath::Atan2(Mdy, Mdx);
						Unit.Vx = (Mdx / Md) * EffSpeed;
						Unit.Vy = (Mdy / Md) * EffSpeed;
						return;
					}
				}
				const FTcnRetreatDecision Rev = EvaluateRetreatReview(UnitIndex, SteerGoalX, SteerGoalY, nullptr);
				if (!Rev.bAllowRetreat)
				{
					return;
				}
			}
		}

		if (Unit.RetryCount <= 1)
		{
			Unit.NavFlags |= TcnNavFlags::Blocked;
			Unit.RetryCount = InitRetryCount(Unit, GoalX, GoalY);
		}
		Unit.Vx = 0.0;
		Unit.Vy = 0.0;
		return;
	}

	Unit.Vx = DirX * EffSpeed;
	Unit.Vy = DirY * EffSpeed;
}

FTcnNavWorld::FTcnSweepHitDecision FTcnNavWorld::HandleSweepHits(
	uint32 UnitIndex,
	const TArray<uint32>& BlockerUnitIndices,
	double DirX,
	double DirY)
{
	FTcnUnitRecord& Unit = Units[UnitIndex];
	bool bHasStationary = false;
	bool bHasOtherBlocker = false;
	bool bIgnoredSideCoop = false;
	bool bHasSameDirCoop = false;
	double MinSameDirCoopSpeed = TNumericLimits<double>::Max();

	for (uint32 BlockerIndex : BlockerUnitIndices)
	{
		FTcnUnitRecord& Blocker = Units[BlockerIndex];
		if (Blocker.IsStationary())
		{
			bHasStationary = true;
			continue;
		}

		const bool bSameCoop = AreCooperators(Unit, Blocker);
		if ((Blocker.YieldFrames > 0 || Blocker.IsRetreatWaiting()) && bSameCoop)
		{
			if (Blocker.IsRetreatWaiting())
			{
				bHasStationary = true;
				continue;
			}
			Unit.YieldFrames = TcnConstants::YieldSelfFrames;
			return FTcnSweepHitDecision{ FTcnSweepHitDecision::EAction::Wait, 0.0 };
		}

		const double BSpeed = FMath::Sqrt(Blocker.Vx * Blocker.Vx + Blocker.Vy * Blocker.Vy);
		if (BSpeed < 1e-3)
		{
			bHasStationary = true;
			continue;
		}
		const double BDirX = Blocker.Vx / BSpeed;
		const double BDirY = Blocker.Vy / BSpeed;
		const double Dot = DirX * BDirX + DirY * BDirY;

		if (bSameCoop && Dot > Tuning.SameDirFollowDot)
		{
			const double RelX = Blocker.X - Unit.X;
			const double RelY = Blocker.Y - Unit.Y;
			const double FwdProj = RelX * DirX + RelY * DirY;
			const double LatDist = FMath::Abs(RelX * (-DirY) + RelY * DirX);
			const double ColSum = Unit.CollisionRadius + Blocker.CollisionRadius;
			const bool bIsAheadInLane = (FwdProj > ColSum * 0.25) && (LatDist < ColSum * 0.62);
			if (!bIsAheadInLane)
			{
				bIgnoredSideCoop = true;
				continue;
			}
			if (BSpeed < MinSameDirCoopSpeed)
			{
				MinSameDirCoopSpeed = BSpeed;
				bHasSameDirCoop = true;
			}
			continue;
		}

		bHasOtherBlocker = true;
		const bool bSameCluster = (Unit.ClusterId != INDEX_NONE) && (Unit.ClusterId == Blocker.ClusterId);
		const bool bSelfHigher = (Unit.Priority > Blocker.Priority)
			|| (Unit.Priority == Blocker.Priority
				&& (bSameCluster ? (UnitIndex < BlockerIndex) : (Unit.MoveSpeed > Blocker.MoveSpeed)));

		if (bSelfHigher && Blocker.YieldFrames <= 0)
		{
			Blocker.YieldFrames = TcnConstants::YieldOtherFrames;
		}
		else
		{
			Unit.YieldFrames = TcnConstants::YieldSelfFrames;
			return FTcnSweepHitDecision{ FTcnSweepHitDecision::EAction::Wait, 0.0 };
		}
	}

	if (!bHasStationary && !bHasOtherBlocker)
	{
		if (bHasSameDirCoop)
		{
			return FTcnSweepHitDecision{ FTcnSweepHitDecision::EAction::Follow, FMath::Max(60.0, MinSameDirCoopSpeed) };
		}
		if (bIgnoredSideCoop)
		{
			return FTcnSweepHitDecision{ FTcnSweepHitDecision::EAction::Clear, 0.0 };
		}
	}
	return FTcnSweepHitDecision{ FTcnSweepHitDecision::EAction::Blocked, 0.0 };
}

int32 FTcnNavWorld::ChooseBypassSide(
	uint32 UnitIndex,
	double GoalX,
	double GoalY,
	const TArray<uint32>& BlockerUnitIndices)
{
	FTcnUnitRecord& Unit = Units[UnitIndex];
	if (Unit.BypassSide != 0 && Unit.BypassLockFrames > 0)
	{
		return Unit.BypassSide;
	}

	const double Gdx = GoalX - Unit.X;
	const double Gdy = GoalY - Unit.Y;
	const double Glen = FMath::Max(1e-6, FMath::Sqrt(Gdx * Gdx + Gdy * Gdy));
	const double LeftX = -Gdy / Glen;
	const double LeftY = Gdx / Glen;

	double SideScore = 0.0;
	if (BlockerUnitIndices.Num() > 0)
	{
		double Bx = 0.0;
		double By = 0.0;
		for (uint32 BIdx : BlockerUnitIndices)
		{
			Bx += Units[BIdx].X;
			By += Units[BIdx].Y;
		}
		Bx /= static_cast<double>(BlockerUnitIndices.Num());
		By /= static_cast<double>(BlockerUnitIndices.Num());
		SideScore = (Unit.X - Bx) * LeftX + (Unit.Y - By) * LeftY;
	}

	if (FMath::Abs(SideScore) < 10.0)
	{
		const double MidOffset = (Unit.Y - PathMap.GetWorldHeight() * 0.5) * LeftY
			+ (Unit.X - PathMap.GetWorldWidth() * 0.5) * LeftX;
		if (FMath::Abs(MidOffset) >= 10.0)
		{
			SideScore = MidOffset;
		}
		else
		{
			SideScore = ((UnitIndex & 1u) == 0u) ? 1.0 : -1.0;
		}
	}

	Unit.BypassSide = (SideScore >= 0.0) ? 1 : -1;
	Unit.BypassLockFrames = FMath::Max(1, Tuning.BypassLockFrames);
	if (Unit.LastObservedBypassSide != 0 && Unit.LastObservedBypassSide != Unit.BypassSide)
	{
		++Diagnostics.BypassSideFlipCount;
	}
	Unit.LastObservedBypassSide = Unit.BypassSide;
	return Unit.BypassSide;
}

FTcnNavWorld::FTcnLocalGoalSpec FTcnNavWorld::ComputeLocalAStarGoal(
	const FTcnUnitRecord& Unit,
	double GoalX,
	double GoalY,
	int32 TargetFootprintId) const
{
	const double Dx = GoalX - Unit.X;
	const double Dy = GoalY - Unit.Y;
	const double Dist = FMath::Sqrt(Dx * Dx + Dy * Dy);
	if (Dist <= 360.0)
	{
		return FTcnLocalGoalSpec{ GoalX, GoalY, TargetFootprintId, 140 };
	}
	const double StepDist = TcnConstants::FormationDistBase;
	const FVector2D LocalGoal = PathMap.ClampCircleCenter(
		FVector2D(Unit.X + (Dx / Dist) * StepDist, Unit.Y + (Dy / Dist) * StepDist),
		Unit.CollisionRadius);
	return FTcnLocalGoalSpec{ LocalGoal.X, LocalGoal.Y, INDEX_NONE, TcnConstants::LocalAStarBudget };
}

bool FTcnNavWorld::IsNextLocalWaypointClear(uint32 UnitIndex, uint32 TargetUnitIndex)
{
	const FTcnUnitRecord& Unit = Units[UnitIndex];
	if (Unit.LocalPath.Num() == 0)
	{
		return false;
	}
	const FTcnWaypoint2D& Wp = Unit.LocalPath[0];
	TArray<uint32> LocalBlockers;
	bool bStaticBlocked = false;
	PathMap.SweepCollectBlockers(
		Wp.X,
		Wp.Y,
		Unit.CollisionRadius,
		UnitIndex,
		TargetUnitIndex,
		LocalBlockers,
		bStaticBlocked);
	if (bStaticBlocked)
	{
		return false;
	}
	for (uint32 BIdx : LocalBlockers)
	{
		if (Units[BIdx].IsStationary())
		{
			return false;
		}
	}
	return true;
}

double FTcnNavWorld::EstimateRemainingLocalCost(const FTcnUnitRecord& Unit) const
{
	if (Unit.LocalPath.Num() == 0)
	{
		return TNumericLimits<double>::Max();
	}
	double Total = TcnMoveDist2D(Unit.X, Unit.Y, Unit.LocalPath[0].X, Unit.LocalPath[0].Y);
	for (int32 Index = 0; Index < Unit.LocalPath.Num() - 1; ++Index)
	{
		Total += TcnMoveDist2D(
			Unit.LocalPath[Index].X,
			Unit.LocalPath[Index].Y,
			Unit.LocalPath[Index + 1].X,
			Unit.LocalPath[Index + 1].Y);
	}
	return (Total / PathMap.GetCellSize()) * static_cast<double>(TcnConstants::CostOrthogonal);
}

void FTcnNavWorld::UpdateUnitTurn(FTcnUnitRecord& Unit)
{
	const int32 TierIdx = FMath::Clamp(Unit.TurnTier, 0, 15);
	const TcnConstants::FTcnTurnTableEntry& Cfg = TcnConstants::TurnTable[TierIdx];
	const double Diff = TcnMoveNormalizeAngle(Unit.TargetFacing - Unit.Facing);
	const double AbsDiff = FMath::Abs(Diff);
	if (AbsDiff < TcnConstants::EpsilonDeadzone)
	{
		Unit.Facing = Unit.TargetFacing;
		Unit.TurnVelocity = 0.0;
		return;
	}
	const double Sign = (Diff >= 0.0) ? 1.0 : -1.0;
	double DesiredRate = Cfg.MaxRate;
	if (AbsDiff < Cfg.DampThresh)
	{
		DesiredRate = Cfg.MaxRate * FMath::Pow(AbsDiff / Cfg.DampThresh, Cfg.DampExp);
	}
	const double MaxStep = FMath::Min(AbsDiff, FMath::Max(Cfg.Accel, DesiredRate));
	Unit.TurnVelocity = Sign * MaxStep;
	Unit.Facing = TcnMoveNormalizeAngle(Unit.Facing + Unit.TurnVelocity);
}

void FTcnNavWorld::UpdateUnitSeparation(uint32 UnitIndex)
{
	FTcnUnitRecord& Unit = Units[UnitIndex];
	const int32 SepIdx = FMath::Clamp(Unit.SepTier, 0, 4);
	const TcnConstants::FTcnSepTableEntry& SepCfg = TcnConstants::SepTable[SepIdx];

	double Fx = 0.0;
	double Fy = 0.0;
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		if (static_cast<uint32>(Index) == UnitIndex)
		{
			continue;
		}
		const FTcnUnitRecord& Nbr = Units[Index];
		if (!Nbr.bActive || Nbr.SepGroup != Unit.SepGroup)
		{
			continue;
		}
		if (Nbr.Priority < Unit.Priority)
		{
			continue;
		}

		const double Rsep = (Unit.CollisionRadius + Nbr.CollisionRadius) * 0.88;
		const double Dx = Unit.X - Nbr.X;
		const double Dy = Unit.Y - Nbr.Y;
		const double Dist = FMath::Sqrt(Dx * Dx + Dy * Dy);
		if (Dist >= Rsep)
		{
			continue;
		}

		if (Dist < TcnConstants::EpsilonDeadzone)
		{
			const double Ang = Rng.NextDouble() * UE_DOUBLE_TWO_PI;
			Fx += FMath::Cos(Ang) * SepCfg.K;
			Fy += FMath::Sin(Ang) * SepCfg.K;
		}
		else
		{
			const double Falloff = 1.0 - Dist / Rsep;
			const double Mag = Falloff * Falloff * SepCfg.K;
			Fx += (Dx / Dist) * Mag;
			Fy += (Dy / Dist) * Mag;
		}
	}

	const double Mag = FMath::Sqrt(Fx * Fx + Fy * Fy);
	if (Mag * SepCfg.P3 < SepCfg.Deadzone)
	{
		Unit.SepX = 0.0;
		Unit.SepY = 0.0;
	}
	else
	{
		Unit.SepX = Fx;
		Unit.SepY = Fy;
	}
}

void FTcnNavWorld::ApplyMoveAndSeparation(uint32 UnitIndex)
{
	FTcnUnitRecord& Unit = Units[UnitIndex];
	if (Unit.MoveSpeed <= 0.0)
	{
		return;
	}

	const bool bWaitingLike = (Unit.YieldFrames > 0) || Unit.IsRetreatWaiting();
	const double SepScale = Unit.bIsEngagedStationary ? 10.0 : (bWaitingLike ? 6.0 : 26.0);
	double Sx = Unit.SepX * SepScale;
	double Sy = Unit.SepY * SepScale;

	const double MoveSpd = FMath::Sqrt(Unit.Vx * Unit.Vx + Unit.Vy * Unit.Vy);
	if (!Unit.bIsEngagedStationary && MoveSpd > 10.0)
	{
		const double Fx = Unit.Vx / MoveSpd;
		const double Fy = Unit.Vy / MoveSpd;
		const double Dot = Sx * Fx + Sy * Fy;
		if (Dot < 0.0)
		{
			Sx -= Fx * Dot * 0.85;
			Sy -= Fy * Dot * 0.85;
		}
	}

	double TotalVx = Unit.Vx + Sx;
	double TotalVy = Unit.Vy + Sy;

	const double Speed = FMath::Sqrt(TotalVx * TotalVx + TotalVy * TotalVy);
	const double Cap = Unit.bIsEngagedStationary ? (Unit.MoveSpeed * 0.2) : (Unit.MoveSpeed * 1.05);
	if (Speed > Cap && Speed > 1e-4)
	{
		TotalVx = (TotalVx / Speed) * Cap;
		TotalVy = (TotalVy / Speed) * Cap;
	}

	if (!Unit.bIsEngagedStationary && MoveSpd > 10.0)
	{
		const double MoveAng = FMath::Atan2(Unit.Vy, Unit.Vx);
		const double Diff = FMath::Abs(TcnMoveNormalizeAngle(MoveAng - Unit.Facing));
		if (Diff > 1.65)
		{
			TotalVx *= TcnConstants::SpeedDecayFactor;
			TotalVy *= TcnConstants::SpeedDecayFactor;
		}
	}

	// 余时消费：若当帧位移跨过当前局部路点，将剩余位移顺滑延续至下一路点
	double RemDist = FMath::Sqrt(TotalVx * TotalVx + TotalVy * TotalVy) * TcnConstants::LogicDt;
	double CurX = Unit.X;
	double CurY = Unit.Y;
	if (!Unit.bIsEngagedStationary && !bWaitingLike && Unit.LocalPath.Num() >= 2 && RemDist > 1e-3)
	{
		const FTcnWaypoint2D Wp0 = Unit.LocalPath[0];
		const double D0 = TcnMoveDist2D(CurX, CurY, Wp0.X, Wp0.Y);
		if (D0 <= RemDist && D0 > 1e-3)
		{
			CurX = Wp0.X;
			CurY = Wp0.Y;
			RemDist -= D0;
			Unit.LocalPath.RemoveAt(0, 1, EAllowShrinking::No);
			const FTcnWaypoint2D& Wp1 = Unit.LocalPath[0];
			const double D1 = FMath::Max(1e-6, TcnMoveDist2D(CurX, CurY, Wp1.X, Wp1.Y));
			CurX += ((Wp1.X - CurX) / D1) * RemDist;
			CurY += ((Wp1.Y - CurY) / D1) * RemDist;
		}
		else
		{
			CurX += TotalVx * TcnConstants::LogicDt;
			CurY += TotalVy * TcnConstants::LogicDt;
		}
	}
	else
	{
		CurX += TotalVx * TcnConstants::LogicDt;
		CurY += TotalVy * TcnConstants::LogicDt;
	}

	const FVector2D Next = PathMap.ClampCircleCenter(FVector2D(CurX, CurY), Unit.CollisionRadius);
	const double Nx = Next.X;
	const double Ny = Next.Y;
	const int32 Ngx = PathMap.WorldToGridX(Nx);
	const int32 Ngy = PathMap.WorldToGridY(Ny);

	if (!PathMap.IsCellStaticBlocked(Ngx, Ngy))
	{
		Unit.X = Nx;
		Unit.Y = Ny;
	}
	else
	{
		if (!PathMap.IsCellStaticBlocked(Ngx, PathMap.WorldToGridY(Unit.Y)))
		{
			Unit.X = Nx;
		}
		else if (!PathMap.IsCellStaticBlocked(PathMap.WorldToGridX(Unit.X), Ngy))
		{
			Unit.Y = Ny;
		}
	}

	Unit.Z = StaticProvider ? StaticProvider->SampleSurfaceHeightZ(Unit.X, Unit.Y) : Config.BoardOriginZ;
	if (Unit.FootprintId != INDEX_NONE)
	{
		PathMap.ReserveUnitFootprintAt(Unit.FootprintId, Unit.X, Unit.Y, Unit.CollisionRadius);
	}
}

void FTcnNavWorld::UpdateDiagnostics()
{
	Diagnostics.FrameCount = FrameCount;
	Diagnostics.SimTime = SimTime;
	Diagnostics.ActiveWallCount = PathMap.GetActiveDynamicWallCount();

	int32 ActiveCount = 0;
	for (const FTcnUnitRecord& Unit : Units)
	{
		if (!Unit.bActive)
		{
			continue;
		}
		++ActiveCount;

		if (!FMath::IsFinite(Unit.X) || !FMath::IsFinite(Unit.Y) || !FMath::IsFinite(Unit.Z)
			|| !FMath::IsFinite(Unit.Vx) || !FMath::IsFinite(Unit.Vy) || !FMath::IsFinite(Unit.Facing))
		{
			++Diagnostics.NaNErrorCount;
		}

		if (!Unit.ForcedMotion.bActive)
		{
			const int32 Gx = PathMap.WorldToGridX(Unit.X);
			const int32 Gy = PathMap.WorldToGridY(Unit.Y);
			if (PathMap.IsCellStaticBlocked(Gx, Gy))
			{
				++Diagnostics.WallOverlapCount;
			}
		}
	}

	Diagnostics.ActiveUnitCount = ActiveCount;
	const int32 InMapFootprints = PathMap.CountActiveUnitFootprintsInMap();
	Diagnostics.GhostFootprintCount = FMath::Max(0, InMapFootprints - ActiveCount);
}

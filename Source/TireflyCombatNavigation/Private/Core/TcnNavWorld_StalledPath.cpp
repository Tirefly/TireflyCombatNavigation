// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnNavWorld.h"



void FTcnNavWorld::TryRecoverStalledPath(
	uint32 UnitIndex,
	uint32 TargetUnitIndex,
	const FTcnLocalPathQuery& Query,
	FTcnLocalPathResult& InOutPath)
{
	FTcnUnitRecord& Unit = Units[UnitIndex];
	FTcnUnitHandle Conflict;
	const int32 Tier = TcnConstants::GetCollisionTier(Unit.CollisionRadius, PathMap.GetCellSize());
	if (!InOutPath.Waypoints.IsEmpty() && Tier >= 2)
	{
		const FTcnWaypoint2D& First = InOutPath.Waypoints[0];
		bool bStaticHit = false;
		PathMap.SweepCollectBlockers(
			First.X,
			First.Y,
			Unit.CollisionRadius,
			UnitIndex,
			TargetUnitIndex,
			ScratchBlockers,
			bStaticHit);
		for (uint32 Other : ScratchBlockers)
		{
			const FTcnUnitRecord& Blocker = Units[Other];
			if (!bStaticHit && !Blocker.ForcedMotion.bActive && Blocker.IsStationary())
			{
				Conflict = MakeHandle(Other);
				break;
			}
		}
	}

	// 不把等待、不同阻挡者、不同目标或不同路点拼成同一个持续阻塞。
	const FVector2D Goal(Query.GoalX, Query.GoalY);
	if (!Conflict.IsValid() || InOutPath.Waypoints.IsEmpty() || Conflict != Unit.StallBlocker ||
		Unit.StallTarget != Unit.TargetHandle || Unit.StallWaypoint != InOutPath.Waypoints[0].CellIdx ||
		!Unit.StallGoal.Equals(Goal, TcnConstants::EpsilonDeadzone))
	{
		Unit.StallBlocker = Conflict;
		Unit.StuckFrames = 0;
		if (Conflict.IsValid())
		{
			const FTcnUnitRecord& Blocker = Units[Conflict.Index];
			Unit.StallTarget = Unit.TargetHandle;
			Unit.StallCenter = FVector2D(Unit.X, Unit.Y);
			Unit.StallBlockerCenter = FVector2D(Blocker.X, Blocker.Y);
			Unit.StallWaypoint = InOutPath.Waypoints[0].CellIdx;
			Unit.StallGoal = Goal;
		}
		return;
	}
	if (Unit.StuckFrames < 2 * TcnConstants::LogicHz || !Pathfinder.HasLocalBudget())
	{
		return;
	}

	// 仅借用本逻辑帧剩余预算。失败保留原有结果，下次尝试前须重新观察两秒。
	FTcnLocalPathQuery Retry = Query;
	const int32 Remaining = Pathfinder.GetFrameLocalBudgetCap() - Pathfinder.GetFrameLocalBudgetUsed();
	Retry.Budget = FMath::Min(Query.Budget, Remaining);
	Retry.bCheckFullFootprint = true;
	FTcnLocalPathResult Recovery = Pathfinder.FindLocalPath(Retry);
	++Diagnostics.LocalAStarCalls;
	++Diagnostics.StalledPathRecoveryAttempts;
	Unit.StuckFrames = 0;
	if (!Recovery.Waypoints.IsEmpty())
	{
		InOutPath = MoveTemp(Recovery);
	}
}

// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnNavWorld.h"



void FTcnNavWorld::InvalidateStaticPaths()
{
	ReleaseInvalidLandings();
	// 撤掉阻挡后，原有绕路的路点可能全部位于脏区外。保留指令，由下一次正常步进按原有预算重新选路。
	for (FTcnUnitRecord& Unit : Units)
	{
		if (!Unit.bActive)
		{
			continue;
		}
		Unit.MacroPath.Reset();
		Unit.MacroIdx = 0;
		Unit.LocalPath.Reset();
		Unit.LocalIdx = 0;
		Unit.LocalPathCost = TNumericLimits<int32>::Max();
		Unit.LocalRepathCooldown = 0;
		Unit.bIsBypassing = false;
		Unit.BypassSide = 0;
		Unit.BypassLockFrames = 0;
		Unit.LastObservedBypassSide = 0;
		Unit.StallBlocker.Reset();
		Unit.StuckFrames = 0;
	}
}

FTcnStaticObstacleHandle FTcnNavWorld::AddStaticObstacle(const FTcnStaticObstacleParams& LocalParams)
{
	const FTcnStaticObstacleHandle Handle = PathMap.AddStaticObstacle(LocalParams);
	if (Handle.IsValid())
	{
		InvalidateStaticPaths();
	}
	return Handle;
}

bool FTcnNavWorld::ReplaceStaticObstacle(
	FTcnStaticObstacleHandle Handle,
	const FTcnStaticObstacleParams& LocalParams)
{
	const bool bChanged = PathMap.ReplaceStaticObstacle(Handle, LocalParams);
	if (bChanged)
	{
		InvalidateStaticPaths();
	}
	return bChanged;
}

bool FTcnNavWorld::RemoveStaticObstacle(FTcnStaticObstacleHandle Handle)
{
	const bool bChanged = PathMap.RemoveStaticObstacle(Handle);
	if (bChanged)
	{
		InvalidateStaticPaths();
	}
	return bChanged;
}

bool FTcnNavWorld::RefreshStaticObstacle(FTcnStaticObstacleHandle Handle)
{
	const bool bChanged = PathMap.RefreshStaticObstacle(Handle);
	if (bChanged)
	{
		InvalidateStaticPaths();
	}
	return bChanged;
}

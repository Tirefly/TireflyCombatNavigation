// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/TcnConstants.h"
#include "Types/TcnHandles.h"
#include "Types/TcnNavTypes.h"

#pragma region DeterministicRng

/** 32 位 xorshift 确定性伪随机数生成器（对齐 JS 基准实现） */
struct FTcnDeterministicRng
{
	uint32 State = TcnConstants::DefaultRngSeed;

	void Seed(uint32 InSeed)
	{
		State = (InSeed != 0u) ? InSeed : TcnConstants::DefaultRngSeed;
	}

	FORCEINLINE uint32 NextUInt32()
	{
		uint32 X = State;
		X ^= (X << 13);
		X ^= (X >> 17);
		X ^= (X << 5);
		State = X;
		return X;
	}

	/** 返回 [0, 1) 区间双精度浮点数 */
	FORCEINLINE double NextDouble()
	{
		return static_cast<double>(NextUInt32()) / 4294967296.0;
	}

	/** 返回 [0, MaxExclusive) 区间确定性整数 */
	FORCEINLINE int32 NextInt(int32 MaxExclusive)
	{
		if (MaxExclusive <= 1)
		{
			return 0;
		}
		return static_cast<int32>(NextUInt32() % static_cast<uint32>(MaxExclusive));
	}

	/** 返回 [MinInclusive, MaxInclusive] 区间确定性整数 */
	FORCEINLINE int32 NextIntRange(int32 MinInclusive, int32 MaxInclusive)
	{
		if (MaxInclusive <= MinInclusive)
		{
			return MinInclusive;
		}
		return MinInclusive + NextInt(MaxInclusive - MinInclusive + 1);
	}
};

#pragma endregion

#pragma region WaypointAndFootprint

/** 2D 导航路点（可选携带细栅格索引） */
struct FTcnWaypoint2D
{
	double X = 0.0;
	double Y = 0.0;
	int32 CellIdx = INDEX_NONE;
};

/** 细栅格离散占位记录（由 FTcnPathMap 统一池化存储，避免单位数组扩容导致指针悬空） */
struct FTcnFootprint
{
	/** 动态单位对应的 FTcnNavWorld 槽位索引；静态障碍为 MAX_uint32 */
	uint32 OwnerUnitIndex = MAX_uint32;
	bool bIsStatic = false;
	int32 IgnoreCount = 0;
	bool bEnabled = true;
	int32 MinX = 0;
	int32 MinY = 0;
	int32 MaxX = -1;
	int32 MaxY = -1;
	uint32 VisitStamp = 0u;
	bool bInMap = false;
};

/** 动态 OBB 墙体运行时记录 */
struct FTcnDynamicWallRecord
{
	uint32 Generation = 0u;
	bool bActive = false;
	double CenterX = 0.0;
	double CenterY = 0.0;
	double Length = 0.0;
	double Thickness = 0.0;
	double NormalAngle = 0.0;
	double NormalX = 1.0;
	double NormalY = 0.0;
	double TangentX = 0.0;
	double TangentY = 1.0;
	int32 MinX = 0;
	int32 MinY = 0;
	int32 MaxX = -1;
	int32 MaxY = -1;
	double Duration = 0.0;
	double Remaining = 0.0;
	uint32 CooperationGroupId = 0u;
	TArray<int32> CoveredCells;
};

#pragma endregion

#pragma region ForcedMotionAndReview

/** 后退前复核状态机子阶段 */
enum class ETcnRetreatReviewPhase : uint8
{
	Idle = 0,
	Waiting,
	Extended,
	Allowed,
};

/** 单位强制位移运行时状态（击退 / 跳背 / 动态墙推开） */
struct FTcnForcedMotionState
{
	bool bActive = false;
	ETcnForcedMotionKind Kind = ETcnForcedMotionKind::None;
	double StartX = 0.0;
	double StartY = 0.0;
	double EndX = 0.0;
	double EndY = 0.0;
	double Elapsed = 0.0;
	double Duration = 0.0;
	double ArcHeight = 0.0;
	bool bReserved = false;
	FTcnUnitHandle ReferenceTarget;
};

/** 后退前复核状态机运行时状态 */
struct FTcnRetreatReviewState
{
	bool bActive = false;
	ETcnRetreatReviewPhase Phase = ETcnRetreatReviewPhase::Idle;
	/** 进入复核的时间戳（秒），热调参数时严禁重置 */
	double Since = 0.0;
	/** 锁定复核瞬间朝目标的单位前向轴 */
	double FwdX = 1.0;
	double FwdY = 0.0;
	/** 锁定复核瞬间的起点坐标（用于 >= 0.9 格净前进判定） */
	double StartX = 0.0;
	double StartY = 0.0;
	/** 上次前向/侧向实达换目标探测时间（秒） */
	double LastRetargetAt = -999.0;
	/** 上次超时逃脱换目标探测时间（秒，独立于 LastRetargetAt） */
	double LastEscapeRetargetAt = -999.0;
};

#pragma endregion

#pragma region UnitAndCluster

/** 纯 C++ 导航单位数据记录（零宿主业务词汇） */
struct FTcnUnitRecord
{
	// 生命周期与代际
	uint32 Generation = 0u;
	bool bActive = false;
	int32 FootprintId = INDEX_NONE;
	uint32 CooperationGroupId = 0u;
	int32 ClusterId = INDEX_NONE;

	// 连续运动与几何属性
	double X = 0.0;
	double Y = 0.0;
	double Z = 0.0;
	double Vx = 0.0;
	double Vy = 0.0;
	double SepX = 0.0;
	double SepY = 0.0;
	int32 SepGroup = 1;
	double Facing = 0.0;
	double TargetFacing = 0.0;
	double TurnVelocity = 0.0;
	double CollisionRadius = 32.0;
	double MoveSpeed = 270.0;
	double EngageRange = 100.0;
	double TurnRate = 0.6;
	int32 Priority = 3;
	int32 TurnTier = 0;
	int32 SepTier = 1;
	bool bHoldPosition = false;
	bool bIsEngagedStationary = false;

	// 当前导航目标与指令
	ETcnOrderType OrderType = ETcnOrderType::None;
	FTcnUnitHandle TargetHandle;
	double GoalX = 0.0;
	double GoalY = 0.0;
	double LastTargetGoalX = 0.0;
	double LastTargetGoalY = 0.0;

	// 宏观与局部路径缓存
	TArray<FTcnWaypoint2D> MacroPath;
	int32 MacroIdx = 0;
	TArray<FTcnWaypoint2D> LocalPath;
	int32 LocalIdx = 0;
	int32 LocalPathCost = TNumericLimits<int32>::Max();
	bool bIsBypassing = false;
	int32 BypassSide = 0;
	int32 BypassLockFrames = 0;
	int32 LastObservedBypassSide = 0;
	uint32 NavFlags = TcnNavFlags::None;

	// 礼让与节流计数
	int32 YieldFrames = 0;
	int32 YieldOtherFrames = 0;
	int32 LocalRepathCooldown = 0;
	int32 RetryCount = 0;
	// 仅记录正常局部路径首点与实际动态扫掠冲突，任一方移动后证据失效。
	FTcnUnitHandle StallBlocker;
	// 即使两个目标位于同一点，也不能继承上一次的阻塞记录。
	FTcnUnitHandle StallTarget;
	// 以首次确认位置限制累计漂移，不仅检查单步速度。
	FVector2D StallCenter = FVector2D::ZeroVector;
	// 阻挡者首次被确认时的局部位置。
	FVector2D StallBlockerCenter = FVector2D::ZeroVector;
	// 指向不同首点或不同推进目标时须重新观察。
	int32 StallWaypoint = INDEX_NONE;
	// 记录当前路段的实际推进目标。
	FVector2D StallGoal = FVector2D::ZeroVector;
	int32 StuckFrames = 0;

	// 最近访问格环形缓冲（防原地绕圈）
	int32 RecentCells[TcnConstants::RecentCellCapacity];
	int32 RecentCellCount = 0;
	int32 RecentCellHead = 0;
	int32 LastCellIdx = INDEX_NONE;

	// 后退前复核与强制位移状态
	FTcnRetreatReviewState RetreatReview;
	FTcnForcedMotionState ForcedMotion;

	FORCEINLINE bool IsRetreatWaiting() const
	{
		return RetreatReview.bActive
			&& (RetreatReview.Phase == ETcnRetreatReviewPhase::Waiting
				|| RetreatReview.Phase == ETcnRetreatReviewPhase::Extended);
	}

	FORCEINLINE bool IsStationary() const
	{
		if (YieldFrames > 0 || IsRetreatWaiting())
		{
			return false;
		}
		return (Vx * Vx + Vy * Vy) < 1e-3;
	}

	void ResetRecentCells()
	{
		RecentCellCount = 0;
		RecentCellHead = 0;
		for (int32 Index = 0; Index < TcnConstants::RecentCellCapacity; ++Index)
		{
			RecentCells[Index] = INDEX_NONE;
		}
	}

	bool HasRecentCell(int32 CellIdx) const
	{
		for (int32 Index = 0; Index < RecentCellCount; ++Index)
		{
			if (RecentCells[Index] == CellIdx)
			{
				return true;
			}
		}
		return false;
	}

	void PushRecentCell(int32 CellIdx)
	{
		if (CellIdx == INDEX_NONE)
		{
			return;
		}
		if (RecentCellCount > 0)
		{
			const int32 LastPos = (RecentCellHead + TcnConstants::RecentCellCapacity - 1) % TcnConstants::RecentCellCapacity;
			if (RecentCells[LastPos] == CellIdx)
			{
				return;
			}
		}
		RecentCells[RecentCellHead] = CellIdx;
		RecentCellHead = (RecentCellHead + 1) % TcnConstants::RecentCellCapacity;
		if (RecentCellCount < TcnConstants::RecentCellCapacity)
		{
			++RecentCellCount;
		}
	}
};

/** 编队指令集群分组记录 */
struct FTcnClusterGroup
{
	int32 ClusterId = INDEX_NONE;
	double GoalX = 0.0;
	double GoalY = 0.0;
	double CenterX = 0.0;
	double CenterY = 0.0;
	double EffectiveSpeed = 0.0;
	double NextFrameMinSpeed = 0.0;
	double MaxRadius = 0.0;
	bool bHasEffectiveSpeed = false;
	bool bHasNextFrameMinSpeed = false;
	TArray<FTcnUnitHandle> Members;
};

#pragma endregion

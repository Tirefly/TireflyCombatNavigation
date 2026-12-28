// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/TcnPathMap.h"
#include "Core/TcnPathfinder.h"
#include "Core/TcnUnitRecord.h"
#include "StaticProvider/TcnStaticNavProvider.h"
#include "Types/TcnHandles.h"
#include "Types/TcnNavTypes.h"

#pragma region KernelEvents

/** 单位后退复核状态切换事件（内核局部记录，帧末由 Subsystem 广播） */
struct FTcnKernelReviewStateEvent
{
	FTcnUnitHandle UnitHandle;
	bool bInReview = false;
	double WaitSeconds = 0.0;
};

/** 单位强制位移落地完成事件（内核局部坐标，帧末由 Subsystem 转换为世界坐标广播） */
struct FTcnKernelForcedMotionEvent
{
	FTcnUnitHandle UnitHandle;
	ETcnForcedMotionKind Kind = ETcnForcedMotionKind::None;
	double LocalX = 0.0;
	double LocalY = 0.0;
	double SurfaceZ = 0.0;
};

/** 动态墙体放置瞬间推开的单位集合事件 */
struct FTcnKernelWallDisplacedEvent
{
	FTcnDynamicWallHandle WallHandle;
	TArray<FTcnUnitHandle> DisplacedUnits;
};

#pragma endregion

#pragma region NavWorld

/**
 * 战斗动态导航与局部避障纯 C++ 内核世界（脱离 AActor / UCharacterMovementComponent，零宿主词汇）
 * 支持默认单实例与底层多实例并发隔离。
 */
class TIREFLYCOMBATNAVIGATION_API FTcnNavWorld
{
public:
	FTcnNavWorld();

	// --- 生命周期与配置 ---

	/** 初始化导航世界（可选绑定静态导航提供者；空指针时按 Config 尺寸创建纯空栅格） */
	void Initialize(const FTcnWorldConfig& InConfig, const ITcnStaticNavProvider* InStaticProvider = nullptr);

	/** 清空全部单位、集群、动态墙并重置帧计数与 PRNG（保留静态地形掩码） */
	void ResetSimulation();

	// 返回当前模拟轮次。只用于识别旧请求，不作为稳定顺序。
	int64 GetSimulationId() const { return PathMap.GetSimulationId(); }

	// 返回此刻尚在内核中等待消费的事件数。
	int32 GetPendingEventCount() const
	{
		return PendingReviewEvents.Num() + PendingForcedMotionEvents.Num() + PendingWallDisplacedEvents.Num();
	}

	// 返回仍在管理的编队数量。
	int32 GetClusterCount() const { return Clusters.Num(); }

	// 返回当前帧已消耗的搜索扩展次数。
	int32 GetLocalBudgetUsed() const { return Pathfinder.GetFrameLocalBudgetUsed(); }

	// 返回指定预留凭据是否仍存在于当前模拟。
	bool IsLandingValid(FTcnLandingHandle Handle) const { return FindLandingIndex(Handle) != INDEX_NONE; }

	/** 运行时热调避障参数（严禁重置正在进行的后退复核计时器） */
	void ApplyTuningOverride(const FTcnNavTuningParams& InTuning);

	/** 添加矩形静态地形障碍（网格坐标） */
	void AddStaticObstacleRect(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY);

	/** 从已绑定的静态导航提供者增量同步指定网格矩形（供 Recast 局部刷新调用） */
	void SyncStaticTerrainRect(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY);

	// 返回新增障碍的代际句柄。所有几何参数均为场地局部值。
	FTcnStaticObstacleHandle AddStaticObstacle(const FTcnStaticObstacleParams& LocalParams);

	// 返回是否已完整替换，失败不改变路径和旧障碍。
	bool ReplaceStaticObstacle(FTcnStaticObstacleHandle Handle, const FTcnStaticObstacleParams& LocalParams);

	// 返回是否已移除指定障碍，不影响同格其他层。
	bool RemoveStaticObstacle(FTcnStaticObstacleHandle Handle);

	// 返回是否成功按原有形状重建栅格覆盖。
	bool RefreshStaticObstacle(FTcnStaticObstacleHandle Handle);

	// 返回合法落点或拒绝原因，不登记、不预留也不使用随机数。
	FTcnLandingResult QueryLanding(const FTcnLandingQuery& Query) const;

	// 按调用顺序重新选点并独占圆形空间，成功返回凭据。
	FTcnLandingResult ReserveLanding(const FTcnLandingQuery& Query, int64 RequestId);

	/**
	 * @param Reservation 本次申请返回的凭据
	 * @param RequestId 原请求身份
	 * @param Spawn 除位置外的登记参数，半径必须与预留一致
	 * @return 成功时返回唯一单位句柄，失败不产生单位。
	 */
	FTcnLandingResult CommitLanding(
		FTcnLandingHandle Reservation,
		int64 RequestId,
		const FTcnUnitSpawnParams& Spawn);

	// 只释放匹配身份的未提交预留，返回操作结果。
	FTcnLandingResult CancelLanding(FTcnLandingHandle Reservation, int64 RequestId);

	// 返回是否仍属于该请求且有效。
	bool IsLandingReservationValid(FTcnLandingHandle Reservation, int64 RequestId) const;

	// 将已登记到该格的预留复制到单格快照。
	void AppendLandingReservations(FTcnCellInfo& Cell) const;

	// --- 单位管理 ---

	// 只检查局部位置和参数，返回拒绝原因，不改动占位。
	ETcnRegistrationResult CheckUnitRegistration(const FTcnUnitSpawnParams& Params) const;

	// 返回新句柄，失败时不占用槽位，可选回传检查结果。
	FTcnUnitHandle RegisterUnit(const FTcnUnitSpawnParams& Params, ETcnRegistrationResult* OutResult = nullptr);

	/** 注销单位并立即释放 Footprint（含半空强制位移中的预留落点，确保零幽灵占位） */
	bool UnregisterUnit(FTcnUnitHandle Handle);

	/** 校验代际句柄是否仍指向活跃单位 */
	bool IsValidUnit(FTcnUnitHandle Handle) const;

	/** 动态更新单位基础导航属性 */
	bool SetUnitMoveSpeed(FTcnUnitHandle Handle, double NewMoveSpeed);
	bool SetUnitEngageRange(FTcnUnitHandle Handle, double NewEngageRange);
	bool SetUnitHoldPosition(FTcnUnitHandle Handle, bool bHold);
	bool SetUnitFacing(FTcnUnitHandle Handle, double NewFacing);
	bool SetUnitPosition(FTcnUnitHandle Handle, double NewX, double NewY);

	// --- 导航指令与策略反转几何仲裁 ---

	/** 对单个单位下达定点移动指令 */
	bool IssueMoveOrder(FTcnUnitHandle Handle, double GoalX, double GoalY);

	/** 对一组单位下达编队推进指令（支持预写初始推进速度，消除首帧洗牌误绕） */
	void IssueGroupOrder(const FTcnGroupOrderParams& Params);

	/** 设置或清空单位追击目标（目标变更自动清过期路径缓存，保留活跃后退复核计时） */
	bool SetUnitTarget(FTcnUnitHandle SelfHandle, FTcnUnitHandle TargetHandle);

	/** 停止单位当前指令 */
	bool StopUnit(FTcnUnitHandle Handle);

	/** 策略反转几何仲裁：在宿主提供的合法候选句柄集中执行三阶段几何筛选 */
	FTcnRetargetResult EvaluateRetargetCandidates(const FTcnRetargetRequest& Request);

	// --- 强制位移与动态墙体 ---

	/** 触发击退 / 跳背 / 墙体推开强制位移（起飞瞬间预约落点占位） */
	bool BeginForcedMotion(FTcnUnitHandle Handle, const FTcnForcedMotionRequest& Request);

	/** 查询指定单位在参考目标身后的合法空位（供宿主跳背候选筛选） */
	bool QueryBehindLandingSpot(
		FTcnUnitHandle JumperHandle,
		FTcnUnitHandle ReferenceTargetHandle,
		double BehindDistance,
		double& OutX,
		double& OutY) const;

	/** 动态添加 OBB 墙体并立刻执行重叠单位平滑推开、半空落点重投影与路径失效 */
	FTcnDynamicWallHandle AddDynamicWall(const FTcnDynamicWallParams& Params);

	/** 主动移除动态墙体（引用计数安全降扣） */
	bool RemoveDynamicWall(FTcnDynamicWallHandle Handle);

	// --- 30Hz 确定性固定步进 ---

	/** 推进一帧 30Hz（dt = 1/30 s）六阶段确定性导航逻辑 */
	void StepFixedFrame();

	// --- 只读查询与诊断 ---

	bool GetUnitSnapshot(FTcnUnitHandle Handle, FTcnUnitNavSnapshot& OutSnapshot) const;
	FTcnUnitHandle GetUnitTarget(FTcnUnitHandle Handle) const;
	bool IsUnitInEngageRange(FTcnUnitHandle SelfHandle, FTcnUnitHandle TargetHandle) const;
	const FTcnWorldDiagnostics& GetDiagnostics() const { return Diagnostics; }
	const FTcnNavTuningParams& GetTuning() const { return Tuning; }
	const FTcnPathMap& GetPathMap() const { return PathMap; }
	FTcnPathMap& GetPathMapMutable() { return PathMap; }
	int32 GetFrameCount() const { return FrameCount; }
	double GetSimTime() const { return SimTime; }
	const FTcnWorldConfig& GetConfig() const { return Config; }
	const ITcnStaticNavProvider* GetStaticProvider() const { return StaticProvider; }
	const TArray<FTcnUnitRecord>& GetUnits() const { return Units; }

	/** 消费并清空当前累积的帧末事件缓冲（确保外部回调不在步进迭代中途重入） */
	void ConsumePendingEvents(
		TArray<FTcnKernelReviewStateEvent>& OutReviewEvents,
		TArray<FTcnKernelForcedMotionEvent>& OutForcedMotionEvents,
		TArray<FTcnKernelWallDisplacedEvent>& OutWallDisplacedEvents);

private:
	// 记录的是最终候选圆，提交时不得重新搜索其他位置。
	struct FReservedLanding
	{
		// 代际凭据与调用方标识分开检查。
		FTcnLandingHandle Handle;
		int64 RequestId = 0;
		// 局部圆心与实际半径。
		FVector2D Center = FVector2D::ZeroVector;
		double Radius = 0.0;
		// 路径图的动态覆盖，按原格号撤销。
		TArray<int32> Cells;
	};

	// 返回只读选点结果，复核既有预留时只排除自身。
	FTcnLandingResult FindLanding(const FTcnLandingQuery& Query, int64 IgnoreSerial) const;

	// 返回当前有效预留的槽位，未找到时返回 INDEX_NONE。
	int32 FindLandingIndex(FTcnLandingHandle Handle) const;

	// 由场地、单位或落点发生变化的写操作主动触发，不让查询产生清理副作用。
	void ReleaseInvalidLandings();

	// 撤销本次预留的动态格，保留同格其他引用。
	void ReleaseLanding(int32 Index);

	// 当前世界内递增，重置模拟也不能复用旧凭据。
	int64 LastLandingSerial = 0;
	// 按宿主申请顺序保存。
	TArray<FReservedLanding> ReservedLandings;

	// 内部辅助结构
	struct FTcnSweepHitDecision
	{
		enum class EAction : uint8
		{
			Blocked = 0,
			Wait,
			Clear,
			Follow,
		};
		EAction Action = EAction::Blocked;
		double FollowSpeed = 0.0;
	};

	struct FTcnRetreatDecision
	{
		bool bAllowRetreat = false;
		bool bNonRetreatStep = false;
	};

	struct FTcnLocalGoalSpec
	{
		double X = 0.0;
		double Y = 0.0;
		int32 TargetFootprintId = INDEX_NONE;
		int32 Budget = TcnConstants::LocalAStarBudget;
	};

	// 句柄解析与几何工具
	FTcnUnitRecord* FindUnit(FTcnUnitHandle Handle);
	const FTcnUnitRecord* FindUnit(FTcnUnitHandle Handle) const;
	FTcnUnitHandle MakeHandle(uint32 UnitIndex) const;
	int32 GetCellIdx(double WorldX, double WorldY) const;
	int32 InitRetryCount(const FTcnUnitRecord& Unit, double GoalX, double GoalY);
	bool IsInEngageRangeInternal(const FTcnUnitRecord& Self, const FTcnUnitRecord& Target, double OverrideRange = -1.0) const;
	bool AreCooperators(const FTcnUnitRecord& A, const FTcnUnitRecord& B) const;
	FTcnClusterGroup* FindClusterById(int32 ClusterId);
	const FTcnClusterGroup* FindClusterById(int32 ClusterId) const;

	// 后退前复核与策略反转（TcnNavWorld_RetreatReview.cpp）
	void ClearRetreatReview(FTcnUnitRecord& Unit);
	void RecordCellAndCheckProgress(FTcnUnitRecord& Unit);
	bool HasMovingFrontOrSideCooperator(uint32 SelfIndex, double FwdX, double FwdY) const;
	bool IsPathRetreating(const FTcnUnitRecord& Unit, const TArray<FTcnWaypoint2D>& Waypoints, double FwdX, double FwdY) const;
	FTcnRetreatDecision EvaluateRetreatReview(
		uint32 UnitIndex,
		double GoalX,
		double GoalY,
		const FTcnLocalPathResult* CandidateRes);
	bool AcceptOrReviewLocalPath(
		uint32 UnitIndex,
		double GoalX,
		double GoalY,
		const FTcnLocalPathResult& Res);

	// 主循环与步进转向分离（TcnNavWorld_Movement.cpp）
	void UpdateClusters();
	void UpdateUnitNav(uint32 UnitIndex);
	/**
	 * 只在重复的动态占位冲突下重新检查原路点。
	 * @param UnitIndex 当前单位槽位
	 * @param TargetUnitIndex 追击对象，普通扫掠时排除
	 * @param Query 当前普通局部查询，保持原有评分、偏侧、预算及目标
	 * @param InOutPath 存在可用恢复路径才替换原结果
	 */
	void TryRecoverStalledPath(
		uint32 UnitIndex,
		uint32 TargetUnitIndex,
		const FTcnLocalPathQuery& Query,
		FTcnLocalPathResult& InOutPath);
	void StepCLrPath(uint32 UnitIndex, double GoalX, double GoalY, uint32 TargetUnitIndex);
	FTcnSweepHitDecision HandleSweepHits(
		uint32 UnitIndex,
		const TArray<uint32>& BlockerUnitIndices,
		double DirX,
		double DirY);
	int32 ChooseBypassSide(
		uint32 UnitIndex,
		double GoalX,
		double GoalY,
		const TArray<uint32>& BlockerUnitIndices);
	FTcnLocalGoalSpec ComputeLocalAStarGoal(
		const FTcnUnitRecord& Unit,
		double GoalX,
		double GoalY,
		int32 TargetFootprintId) const;
	bool IsNextLocalWaypointClear(uint32 UnitIndex, uint32 TargetUnitIndex);
	double EstimateRemainingLocalCost(const FTcnUnitRecord& Unit) const;
	void UpdateUnitTurn(FTcnUnitRecord& Unit);
	void UpdateUnitSeparation(uint32 UnitIndex);
	void ApplyMoveAndSeparation(uint32 UnitIndex);
	void UpdateDiagnostics();

	// 强制位移（TcnNavWorld_ForcedMotion.cpp）
	bool FindNearestFreeLandingPos(
		uint32 SelfUnitIndex,
		double TargetX,
		double TargetY,
		uint32 IgnoreUnitIndex,
		int32 MaxRings,
		double& OutX,
		double& OutY) const;
	bool FindBehindLandingSpotInternal(
		uint32 JumperIndex,
		uint32 ReferenceIndex,
		double BehindDistance,
		double& OutX,
		double& OutY) const;
	void ComputeKnockbackLanding(
		uint32 UnitIndex,
		double DirX,
		double DirY,
		double Distance,
		double& OutX,
		double& OutY) const;
	void StartForcedMotionInternal(uint32 UnitIndex, const FTcnForcedMotionState& Motion);
	void StepForcedMotion(uint32 UnitIndex);

	// 静态层变化后清除过期路点，保留已有指令、预留和复核时钟。
	void InvalidateStaticPaths();

	// 动态墙体（TcnNavWorld_DynamicWall.cpp）
	void UpdateDynamicWalls();
	bool IsPointInsideWall(const FTcnDynamicWallRecord& Wall, double WorldX, double WorldY, double ExtraRadius) const;
	void ResolveDynamicWallPlacement(FTcnDynamicWallHandle WallHandle);

	// 内部数据成员
	FTcnWorldConfig Config;
	FTcnNavTuningParams Tuning;
	const ITcnStaticNavProvider* StaticProvider = nullptr;
	FTcnPathMap PathMap;
	FTcnPathfinder Pathfinder;
	FTcnDeterministicRng Rng;

	TArray<FTcnUnitRecord> Units;
	TArray<uint32> FreeUnitIndices;
	TArray<FTcnClusterGroup> Clusters;
	int32 NextClusterId = 1;

	// 复用缓冲（避免每帧堆分配）
	TArray<uint32> ShuffledActiveIndices;
	TArray<uint32> ScratchBlockers;
	TArray<uint32> ScratchStationaryBlockers;

	int32 FrameCount = 0;
	double SimTime = 0.0;
	FTcnWorldDiagnostics Diagnostics;

	// 帧末事件缓冲（由外部托管层在 StepFixedFrame / AddDynamicWall 后安全派发）
	TArray<FTcnKernelReviewStateEvent> PendingReviewEvents;
	TArray<FTcnKernelForcedMotionEvent> PendingForcedMotionEvents;
	TArray<FTcnKernelWallDisplacedEvent> PendingWallDisplacedEvents;
};

#pragma endregion

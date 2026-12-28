// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Core/TcnBoardTransform.h"
#include "Core/TcnNavWorld.h"
#include "Data/TcnNavTuningDataAsset.h"
#include "StaticProvider/TcnStaticNavProvider.h"
#include "Types/TcnHandles.h"
#include "Types/TcnLandingTypes.h"
#include "Types/TcnNavTypes.h"
#include "Types/TcnNavWorldState.h"
#include "Types/TcnSpatialTypes.h"
#include "TcnNavSubsystem.generated.h"

#pragma region Delegates

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(
	FTcnOnUnitReviewStateChanged,
	FTcnNavWorldHandle, WorldHandle,
	FTcnUnitHandle, UnitHandle,
	bool, bInReview,
	float, WaitSeconds);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(
	FTcnOnForcedMotionCompleted,
	FTcnNavWorldHandle, WorldHandle,
	FTcnUnitHandle, UnitHandle,
	ETcnForcedMotionKind, Kind,
	FVector, LandingLocation);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FTcnOnDynamicWallDisplacedUnits,
	FTcnNavWorldHandle, WorldHandle,
	FTcnDynamicWallHandle, WallHandle,
	const TArray<FTcnUnitHandle>&, DisplacedUnits);

#pragma endregion

#pragma region NavSubsystem

/**
 * 战斗导航运行时世界子系统：
 * - 管理一个或多个独立的 FTcnNavWorld 实例（按代际句柄索引）；
 * - 统一在接口边界执行世界坐标与内核局部坐标间的水平刚体变换；
 * - 驱动 30Hz 固定步长推进，维护渲染插值快照，并在帧末安全广播原生动态多播委托。
 */
UCLASS()
class TIREFLYCOMBATNAVIGATION_API UTcnNavSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// ~Begin USubsystem Interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	// ~End USubsystem Interface

	// ~Begin FTickableGameObject Interface
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual ETickableTickType GetTickableTickType() const override;
	virtual bool IsTickable() const override;
	// ~End FTickableGameObject Interface

#pragma region WorldManagement

	/** 创建导航世界并返回代际句柄；bUseRecastNavMesh=true 时自动构建 FTcnRecastNavProvider */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|World")
	FTcnNavWorldHandle CreateNavWorld(const FTcnWorldInitParams& InitParams);

	/** 销毁指定导航世界，后续对其句柄的调用将安全失效 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|World")
	void DestroyNavWorld(FTcnNavWorldHandle WorldHandle);

	/** 检查导航世界句柄是否仍然有效 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|World")
	bool IsNavWorldValid(FTcnNavWorldHandle WorldHandle) const;

	/** 重置指定世界内的全部单位、动态墙与仿真时钟（保留静态地图缓存） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|World")
	void ResetNavWorld(FTcnNavWorldHandle WorldHandle);

	// 原地清场并返回前后快照。无效世界返回失败，不影响其他场地。
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Lifecycle")
	FTcnNavResetResult ResetNavWorldWithResult(FTcnNavWorldHandle WorldHandle);

	// 返回当前模拟与静态场地的只读快照，失败时 bValid 为假。
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Lifecycle")
	FTcnNavWorldState GetNavWorldState(FTcnNavWorldHandle WorldHandle) const;

	// 返回调用方保留的轮次是否仍是当前世界的活动模拟。
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Lifecycle")
	bool IsSimulationCurrent(FTcnNavWorldHandle WorldHandle, int64 SimulationId) const;

	// 返回该单位是否归属于当前模拟且尚未注销。
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Lifecycle")
	bool IsUnitValidInWorld(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle) const;

	// 返回该动态墙是否归属于当前模拟且尚未移除。
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Lifecycle")
	bool IsDynamicWallValidInWorld(FTcnNavWorldHandle WorldHandle, FTcnDynamicWallHandle WallHandle) const;

	// 返回该落点凭据是否归属于当前模拟且尚未消费。提交时仍要校验申请人。
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Lifecycle")
	bool IsLandingValidInWorld(FTcnNavWorldHandle WorldHandle, FTcnLandingHandle Reservation) const;

	/** 切换指定世界的自动 Tick 开关 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|World")
	void SetNavWorldAutoTick(FTcnNavWorldHandle WorldHandle, bool bEnableAutoTick);

	/** 手动推进指定世界固定 1 帧（1/30 秒） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|World")
	void StepNavWorldFixedFrame(FTcnNavWorldHandle WorldHandle);

	/** 热更新指定世界的调优参数（直接传结构体） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|World")
	void ApplyTuningOverride(FTcnNavWorldHandle WorldHandle, const FTcnNavTuningParams& TuningParams);

	/** 通过配置资产热更新指定世界的调优参数 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|World")
	void ApplyTuningDataAsset(FTcnNavWorldHandle WorldHandle, const UTcnNavTuningDataAsset* TuningAsset);

	/** 增量刷新指定世界包围盒内的静态导航数据（Recast 动态障碍变更后调用） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|World")
	void RefreshStaticNavBounds(FTcnNavWorldHandle WorldHandle, const FBox& WorldBounds);

	/** 向指定世界添加矩形静态网格障碍（网格坐标） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|World")
	void AddStaticObstacleRect(FTcnNavWorldHandle WorldHandle, int32 MinX, int32 MinY, int32 MaxX, int32 MaxY);

#pragma endregion

	// 几何换算与原位注册
#pragma region BoardSpace

public:
	/**
	 * @param WorldHandle 指定场地
	 * @param LocalPosition 相对局部原点的位置
	 * @param OutWorldPosition 变换后的世界位置
	 * @return 场地有效且坐标可转换时返回真，不裁剪界外点。
	 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|BoardSpace")
	bool NavLocalToWorld(FTcnNavWorldHandle WorldHandle, FVector LocalPosition, FVector& OutWorldPosition) const;

	/**
	 * @param WorldHandle 指定场地
	 * @param WorldPosition 世界位置
	 * @param OutLocalPosition 相对局部原点的位置
	 * @return 逆变换成功时返回真。
	 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|BoardSpace")
	bool NavWorldToLocal(FTcnNavWorldHandle WorldHandle, FVector WorldPosition, FVector& OutLocalPosition) const;

	/**
	 * @param WorldHandle 指定场地
	 * @param LocalVector 局部向量
	 * @param OutWorldVector 不叠加平移的世界向量
	 * @return 旋转成功时返回真。
	 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|BoardSpace")
	bool NavLocalVectorToWorld(FTcnNavWorldHandle WorldHandle, FVector LocalVector, FVector& OutWorldVector) const;

	/**
	 * @param WorldHandle 指定场地
	 * @param WorldVector 世界向量
	 * @param OutLocalVector 不叠加平移的局部向量
	 * @return 逆旋转成功时返回真。
	 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|BoardSpace")
	bool NavWorldVectorToLocal(FTcnNavWorldHandle WorldHandle, FVector WorldVector, FVector& OutLocalVector) const;

	// 只读预检世界空间参数，返回参数与完整圆外框检查结果。
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|BoardSpace")
	ETcnRegistrationResult CheckUnitRegistration(FTcnNavWorldHandle WorldHandle, const FTcnUnitSpawnParams& SpawnParams) const;

	/**
	 * @param WorldHandle 指定场地
	 * @param SpawnParams 世界位置、朝向弧度与导航属性
	 * @param OutUnit 成功时为新单位，失败时为无效句柄
	 * @param OutResult 原位登记的判定结果
	 * @return 完成登记时返回真，失败时不修改已有占位。
	 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|BoardSpace")
	bool TryRegisterUnit(
		FTcnNavWorldHandle WorldHandle,
		const FTcnUnitSpawnParams& SpawnParams,
		FTcnUnitHandle& OutUnit,
		ETcnRegistrationResult& OutResult);

	/**
	 * @param WorldHandle 指定场地
	 * @param UnitHandle 已登记的导航单位
	 * @param WorldFacingRadians 世界水平角，单位为弧度
	 * @return 成功设置逻辑朝向并同步插值起点时返回真。
	 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|BoardSpace")
	bool SetUnitFacing(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle, double WorldFacingRadians);

	/**
	 * @param WorldHandle 指定场地
	 * @param UnitHandle 已登记的导航单位
	 * @param OutSnapshot 原始内核快照，XY、朝向和速度为局部值，Z 为绝对高度
	 * @return 读到有效单位时返回真，供坐标对照。
	 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|BoardSpace")
	bool TryGetLocalUnitSnapshot(
		FTcnNavWorldHandle WorldHandle,
		FTcnUnitHandle UnitHandle,
		FTcnUnitNavSnapshot& OutSnapshot) const;

#pragma endregion


	// 静态矩形和导航只读视图
#pragma region SpatialQueries

public:
	// 返回世界矩形覆盖的新障碍句柄，空覆盖或输入无效时返回无效句柄。
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|StaticObstacle")
	FTcnStaticObstacleHandle AddStaticObstacle(FTcnNavWorldHandle WorldHandle, const FTcnStaticObstacleParams& Params);

	/**
	 * @param WorldHandle 所属导航世界
	 * @param Handle 仍有效的障碍身份
	 * @param Params 世界空间下的新矩形
	 * @return 替换是否成功，失败不撤去旧阻挡。
	 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|StaticObstacle")
	bool ReplaceStaticObstacle(
		FTcnNavWorldHandle WorldHandle,
		FTcnStaticObstacleHandle Handle,
		const FTcnStaticObstacleParams& Params);

	// 返回是否成功移除该层，不影响地形、其他静障与动态墙。
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|StaticObstacle")
	bool RemoveStaticObstacle(FTcnNavWorldHandle WorldHandle, FTcnStaticObstacleHandle Handle);

	// 重新栅格化已登记的矩形并使旧路径失效，返回操作是否成功。
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|StaticObstacle")
	bool RefreshStaticObstacle(FTcnNavWorldHandle WorldHandle, FTcnStaticObstacleHandle Handle);

	/**
	 * @param WorldHandle 所属导航世界
	 * @param Handle 障碍身份
	 * @param OutCells 本层真实覆盖格的副本，按行优先排序
	 * @return 身份属于该世界并仍在使用时返回真。
	 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|StaticObstacle")
	bool TryGetStaticObstacleCells(
		FTcnNavWorldHandle WorldHandle,
		FTcnStaticObstacleHandle Handle,
		TArray<FIntPoint>& OutCells) const;

	// 返回当前实际地面来源，世界失效时返回 GS_Invalid。
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Cell")
	ETcnGroundSource GetGroundSource(FTcnNavWorldHandle WorldHandle) const;

	/**
	 * @param WorldHandle 所属导航世界
	 * @param Cell 零基局部格号
	 * @param OutCell 格心、地形、阻挡和单位占位
	 * @return 成功读出一格时返回真，不代表该格可通行。
	 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Cell")
	bool TryGetNavCell(
		FTcnNavWorldHandle WorldHandle,
		FIntPoint Cell,
		FTcnCellInfo& OutCell) const;

	/**
	 * @param WorldHandle 所属导航世界
	 * @param WorldPosition 世界水平位置，忽略输入 Z
	 * @param OutCell 与按格号查询相同的快照
	 * @return 世界有效且点位于实际物理外框内时返回真。
	 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Cell")
	bool TryGetNavCellAtWorld(
		FTcnNavWorldHandle WorldHandle,
		FVector WorldPosition,
		FTcnCellInfo& OutCell) const;

	/**
	 * @param WorldHandle 所属导航世界
	 * @param UnitHandle 要观察的单位
	 * @param OutPath 现存指令、目标、路径点和强制移动预留
	 * @return 单位有效时返回真，无指令也可读取。
	 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Path")
	bool TryGetUnitPath(
		FTcnNavWorldHandle WorldHandle,
		FTcnUnitHandle UnitHandle,
		FTcnPathInfo& OutPath) const;

#pragma endregion


	// 单位登记前的空间申请
#pragma region Landing

public:
	// 只读查询，返回世界空间实际点或未能放置的原因。
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Landing")
	FTcnLandingResult QueryLanding(FTcnNavWorldHandle WorldHandle, const FTcnLandingQuery& Query) const;

	/**
	 * @param WorldHandle 所属导航世界
	 * @param Query 世界空间查询条件，按调用顺序重新验证
	 * @param RequestId 调用方提供的正数标识，同一世界的各有效请求必须互异
	 * @return 申请成功时包含实际位置和独占凭据。
	 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Landing")
	FTcnLandingResult ReserveLanding(
		FTcnNavWorldHandle WorldHandle,
		const FTcnLandingQuery& Query,
		int64 RequestId);

	/**
	 * @param WorldHandle 所属导航世界
	 * @param Reservation 申请成功时返回的凭据
	 * @param RequestId 原请求身份
	 * @param Spawn 位置使用预留点，其余参数包括实际半径、世界朝向由调用方提供
	 * @return 成功时返回已登记单位及其世界位置，原请求提交后凭据即被消费。
	 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Landing")
	FTcnLandingResult CommitLanding(
		FTcnNavWorldHandle WorldHandle,
		FTcnLandingHandle Reservation,
		int64 RequestId,
		const FTcnUnitSpawnParams& Spawn);

	/**
	 * @param WorldHandle 所属导航世界
	 * @param Reservation 需要撤销的凭据
	 * @param RequestId 原请求身份
	 * @return 匹配后释放空间，不影响已登记单位或其他请求。
	 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Landing")
	FTcnLandingResult CancelLanding(
		FTcnNavWorldHandle WorldHandle,
		FTcnLandingHandle Reservation,
		int64 RequestId);

	/**
	 * @param WorldHandle 所属导航世界
	 * @param Reservation 需要检查的凭据
	 * @param RequestId 需要核实的原请求身份
	 * @return 凭据仍有效且属于原请求时返回真。
	 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Landing")
	bool IsLandingReservationValid(
		FTcnNavWorldHandle WorldHandle,
		FTcnLandingHandle Reservation,
		int64 RequestId) const;

#pragma endregion


#pragma region UnitControl

	/** 注册单位（SpawnParams.X/Y 为世界坐标） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Unit")
	FTcnUnitHandle RegisterUnit(FTcnNavWorldHandle WorldHandle, const FTcnUnitSpawnParams& SpawnParams);

	/** 注销单位并立刻释放其占位 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Unit")
	void UnregisterUnit(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle);

	/** 设置单位追踪目标单位 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Unit")
	void SetUnitTarget(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle, FTcnUnitHandle TargetHandle);

	/** 设置单位定点移动目标（世界坐标） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Unit")
	void SetUnitMoveGoal(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle, FVector2D WorldGoal);

	/** 对一组单位下达编队推进指令（Params.GoalX/Y 为世界坐标） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Unit")
	void IssueGroupOrder(FTcnNavWorldHandle WorldHandle, const FTcnGroupOrderParams& Params);

	/** 清空单位移动/追踪指令 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Unit")
	void ClearUnitOrder(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle);

	/** 同步更新单位运行时动态属性（移速、接敌停步距离、原地保持状态） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Unit")
	void UpdateUnitDynamicStats(
		FTcnNavWorldHandle WorldHandle,
		FTcnUnitHandle UnitHandle,
		const FTcnUnitDynamicStats& Stats);

	/** 策略反转几何仲裁：在宿主提供的合法候选句柄集中执行三阶段几何筛选 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Retarget")
	FTcnRetargetResult EvaluateRetargetCandidates(FTcnNavWorldHandle WorldHandle, const FTcnRetargetRequest& Request);

	/** 触发击退 / 跳背 / 墙体推开强制位移 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|ForcedMotion")
	bool BeginForcedMotion(
		FTcnNavWorldHandle WorldHandle,
		FTcnUnitHandle UnitHandle,
		const FTcnForcedMotionRequest& Request);

	/** 查询指定单位在参考目标身后的合法空位（输出世界坐标） */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|ForcedMotion")
	bool QueryBehindLandingSpot(
		FTcnNavWorldHandle WorldHandle,
		FTcnUnitHandle JumperHandle,
		FTcnUnitHandle ReferenceTargetHandle,
		double BehindDistance,
		FVector& OutWorldLocation) const;

#pragma endregion

#pragma region DynamicWalls

	/** 添加动态障碍墙（Params.CenterX/Y 为世界坐标） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Wall")
	FTcnDynamicWallHandle AddDynamicWall(FTcnNavWorldHandle WorldHandle, const FTcnDynamicWallParams& Params);

	/** 手动移除动态障碍墙 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Wall")
	void RemoveDynamicWall(FTcnNavWorldHandle WorldHandle, FTcnDynamicWallHandle WallHandle);

#pragma endregion

#pragma region Queries

	/** 按值获取单位当前逻辑快照（X/Y/Z 为世界坐标） */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Query")
	FTcnUnitNavSnapshot GetUnitSnapshot(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle) const;

	/** 尝试获取单位当前逻辑快照 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Query")
	bool TryGetUnitSnapshot(
		FTcnNavWorldHandle WorldHandle,
		FTcnUnitHandle UnitHandle,
		FTcnUnitNavSnapshot& OutSnapshot) const;

	/** 获取单位用于渲染表现层的平滑插值位姿（基于 30Hz 固定帧累加器 Alpha） */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Query")
	FTcnUnitInterpolatedPose GetUnitInterpolatedPose(FTcnNavWorldHandle WorldHandle, FTcnUnitHandle UnitHandle) const;

	/** 按值获取世界诊断统计 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Query")
	FTcnWorldDiagnostics GetWorldDiagnostics(FTcnNavWorldHandle WorldHandle) const;

	/** 获取世界当前已推进逻辑帧数 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Query")
	int32 GetWorldFrameCount(FTcnNavWorldHandle WorldHandle) const;

	/** 获取世界累计逻辑仿真时间（秒） */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Query")
	double GetWorldSimTime(FTcnNavWorldHandle WorldHandle) const;

	/** 获取世界棋盘原点（世界坐标） */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Query")
	FVector GetWorldBoardOrigin(FTcnNavWorldHandle WorldHandle) const;

#pragma endregion

#pragma region NativeAccessors

	/** 仅 C++ 内部/Debug 模块只读访问内核世界指针 */
	const FTcnNavWorld* FindNavWorldNative(FTcnNavWorldHandle WorldHandle) const;

	// 按值返回调试绘制使用的水平变换，无效句柄返回恒等变换。
	FTcnBoardTransform GetBoardTransform(FTcnNavWorldHandle WorldHandle) const;

	/** 枚举当前所有活跃导航世界句柄（供 DebugDraw 模块遍历） */
	void GetActiveWorldHandles(TArray<FTcnNavWorldHandle>& OutHandles) const;

#pragma endregion

#pragma region Events

	/** 单位进入或退出后退复核窗口时在帧末广播 */
	UPROPERTY(BlueprintAssignable, Category = "Tirefly|CombatNavigation|Events")
	FTcnOnUnitReviewStateChanged OnUnitReviewStateChanged;

	/** 单位强制位移落地完成时在帧末广播 */
	UPROPERTY(BlueprintAssignable, Category = "Tirefly|CombatNavigation|Events")
	FTcnOnForcedMotionCompleted OnForcedMotionCompleted;

	/** 动态墙体放置瞬间推开重叠单位时广播 */
	UPROPERTY(BlueprintAssignable, Category = "Tirefly|CombatNavigation|Events")
	FTcnOnDynamicWallDisplacedUnits OnDynamicWallDisplacedUnits;

#pragma endregion

private:
	struct FPrevUnitPose
	{
		double LocalX = 0.0;
		double LocalY = 0.0;
		double SurfaceZ = 0.0;
		double Facing = 0.0;
	};

	struct FManagedNavWorld
	{
		uint32 Generation = 0u;
		// 保留至本世界销毁，不随 ResetNavWorld 变化。
		int64 Scope = 0;
		// 已取出内核但尚未开始广播，含嵌套派发中的外层剩余事件。
		int32 PendingDispatchCount = 0;
		bool bActive = false;
		bool bAutoTick = true;
		FTcnBoardTransform Board;
		double FixedAccumulator = 0.0;
		TUniquePtr<ITcnStaticNavProvider> StaticProvider;
		FTcnNavWorld KernelWorld;
		TMap<uint32, FPrevUnitPose> PrevPoses;
	};

	FManagedNavWorld* FindManagedWorld(FTcnNavWorldHandle Handle);
	const FManagedNavWorld* FindManagedWorld(FTcnNavWorldHandle Handle) const;
	void CapturePrevPoses(FManagedNavWorld& Managed);
	void StepManagedWorldOnce(FTcnNavWorldHandle WorldHandle, FManagedNavWorld& Managed);
	void DispatchPendingEvents(FTcnNavWorldHandle WorldHandle, FManagedNavWorld& Managed);

	// 多世界扩容不得搬迁内核，寻路器持有同一实例内的 PathMap 地址。
	TArray<TUniquePtr<FManagedNavWorld>> ManagedWorlds;
	TArray<uint32> FreeWorldIndices;
	int32 ActiveWorldCount = 0;
};

#pragma endregion

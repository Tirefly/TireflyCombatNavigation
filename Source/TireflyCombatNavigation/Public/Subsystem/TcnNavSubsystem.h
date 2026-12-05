// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Core/TcnNavWorld.h"
#include "Data/TcnNavTuningDataAsset.h"
#include "StaticProvider/TcnStaticNavProvider.h"
#include "Types/TcnHandles.h"
#include "Types/TcnNavTypes.h"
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
 * - 统一在接口边界执行 BoardOrigin 世界坐标 <-> 内核局部坐标平移；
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
		bool bActive = false;
		bool bAutoTick = true;
		FVector BoardOrigin = FVector::ZeroVector;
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

	TArray<FManagedNavWorld> ManagedWorlds;
	TArray<uint32> FreeWorldIndices;
	int32 ActiveWorldCount = 0;
};

#pragma endregion

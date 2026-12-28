// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Types/TcnHandles.h"
#include "Types/TcnNavTypes.h"
#include "TcnNavSyncComponent.generated.h"

#pragma region NavSyncComponent

/**
 * 战斗导航表现层同步组件：
 * 挂载在任意 AActor 上，每帧从 UTcnNavSubsystem 读取 30Hz 插值位姿，
 * 驱动 Actor 的世界位置与平滑朝向（支持 2.5D 表面高度与强制位移抛物线）。
 */
UCLASS(ClassGroup = (Tirefly), meta = (BlueprintSpawnableComponent))
class TIREFLYCOMBATNAVIGATION_API UTcnNavSyncComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTcnNavSyncComponent();

	// ~Begin UActorComponent Interface
	virtual void TickComponent(
		float DeltaTime,
		ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	// ~End UActorComponent Interface

	/** 绑定到指定导航世界中的单位句柄 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Sync")
	void BindToNavUnit(FTcnNavWorldHandle InWorldHandle, FTcnUnitHandle InUnitHandle);

	/** 解除当前导航单位绑定 */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Sync")
	void UnbindFromNavUnit();

	// 仅两项身份都匹配才解绑。迟到的解绑请求不能解除其他轮次的新绑定。
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Sync")
	bool UnbindIfMatches(FTcnNavWorldHandle ExpectedWorld, FTcnUnitHandle ExpectedUnit);

	/** 检查组件是否已绑定有效导航句柄 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Sync")
	bool IsBoundToNavUnit() const;

	/** 获取当前绑定的导航世界句柄 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Sync")
	FTcnNavWorldHandle GetBoundWorldHandle() const { return WorldHandle; }

	/** 获取当前绑定的导航单位句柄 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Sync")
	FTcnUnitHandle GetBoundUnitHandle() const { return UnitHandle; }

	/** 立即执行一次位姿同步（注册或传送后调用） */
	UFUNCTION(BlueprintCallable, Category = "Tirefly|CombatNavigation|Sync")
	bool SyncNow();

	/** 额外 Z 轴视觉偏移（如角色胶囊半高，厘米） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Sync")
	float VisualZOffset = 0.0f;

	/** 是否同步 Z 轴高度（关闭时保留 Actor 当前 Z） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Sync")
	bool bSyncZFromSurface = true;

	/** 是否同步 Actor Yaw 旋转 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Sync")
	bool bSyncActorRotation = true;

	/** 旋转平滑插值速度（0 表示直接对齐，>0 使用 RInterpTo） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Sync", meta = (ClampMin = "0.0"))
	float RotationInterpSpeed = 14.0f;

	/** 额外朝向 Yaw 偏移（度，适配不同网格前向轴） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Sync")
	float FacingYawOffsetDegrees = 0.0f;

	/** 组件 EndPlay 时是否自动从 Subsystem 注销该导航单位 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Sync")
	bool bUnregisterUnitOnEndPlay = false;

private:
	bool ApplyPoseFromSubsystem(float DeltaTime, bool bSnapRotation);

	FTcnNavWorldHandle WorldHandle;
	FTcnUnitHandle UnitHandle;
};

#pragma endregion

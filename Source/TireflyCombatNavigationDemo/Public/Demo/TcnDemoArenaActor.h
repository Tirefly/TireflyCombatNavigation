// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Demo/TcnDemoCombatRules.h"
#include "Demo/TcnDemoTypes.h"
#include "TcnDemoArenaActor.generated.h"

class STcnDemoHudWidget;
class SWidget;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

#pragma region DemoArenaActor

/**
 * 3D 战斗导航纯程序化演示战场 Actor：
 * - 零外部美术 / 蓝图 / SoloAS 依赖，全部网格使用 UE 内置 BasicShapes + 动态材质实例；
 * - 内部通过 FTcnDemoCombatRules 仅调用 UTcnNavSubsystem 公共 API 驱动 6 大场景与三兵种战斗；
 * - 通过 UTcnNavSubsystem::FindNavWorldNative 自绘 4 项底层调试覆盖层，零 DeveloperTool 依赖；
 * - 支持在 L_TcnDemo 中运行，也支持拖入任意空关卡独立自举运行。
 */
UCLASS()
class TIREFLYCOMBATNAVIGATIONDEMO_API ATcnDemoArenaActor : public AActor
{
	GENERATED_BODY()

public:
	ATcnDemoArenaActor();

	// ~Begin AActor Interface
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	// ~End AActor Interface

#pragma region ArenaControls

	/** 载入指定压测场景并重建静态障碍与单位视觉 */
	void LoadScenario(ETcnDemoScenarioId ScenarioId, bool bKeepTeamStats = true);

	/** 开始或继续仿真 */
	void StartTest();

	/** 暂停仿真 */
	void PauseTest();

	/** 继续仿真 */
	void ResumeTest();

	/** 重置回最近保存的布阵快照 */
	void ResetTest();

	/** 暂停或布阵态下单步推进 1 帧（1/30s） */
	void StepSingleFrame();

	/** 设置运行倍速（0.25x–4.0x） */
	void SetTimeScale(double NewScale);
	double GetTimeScale() const { return TimeScale; }

	/** 在默认阵营区域添加一个单位 */
	int32 SpawnUnitDefault(ETcnDemoTeam Team, ETcnDemoArchetype Archetype);

	/** 删除当前全部选中单位 */
	void DeleteSelectedUnits();

	/** 应用导航热调参数 */
	void ApplyTuning(const FTcnNavTuningParams& NewTuning);

	/** 恢复整合默认热调参数 */
	void RestoreDefaultTuning();

	/** 一键退化纯 WC3 模式 */
	void ApplyPureWc3Tuning();

	/** 更新指定阵营与兵种的属性 */
	void UpdateTeamUnitStats(ETcnDemoTeam Team, ETcnDemoArchetype Archetype, const FTcnDemoUnitStats& NewStats);

	/** 获取当前棋盘中心（世界坐标） */
	FVector GetBoardCenter() const { return GetActorLocation(); }

	/** 获取当前棋盘原点（世界坐标，对应内核 (0, 0)） */
	FVector GetBoardOrigin() const { return CombatRules.GetBoardOrigin(); }

	/** 获取单位当前渲染世界坐标（供 RTS 拾取与头顶血蓝条投影） */
	bool GetUnitRenderLocation(int32 UnitId, FVector& OutLocation) const;

	/** 判断鼠标当前是否位于 Slate HUD 交互侧边栏或下拉菜单上 */
	bool IsPointerOverHud() const;

	const FTcnDemoCombatRules& GetCombatRules() const { return CombatRules; }
	FTcnDemoCombatRules& GetCombatRulesMutable() { return CombatRules; }

	const FTcnDemoDebugOptions& GetDebugOptions() const { return DebugOptions; }
	FTcnDemoDebugOptions& GetDebugOptionsMutable() { return DebugOptions; }

#pragma endregion

#pragma region ArenaConfig

	/** 启动时默认载入的压测场景 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo")
	ETcnDemoScenarioId DefaultScenario = ETcnDemoScenarioId::Dense32v32;

	/** 默认运行倍速 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo", meta = (ClampMin = "0.25", ClampMax = "4.0"))
	double TimeScale = 1.0;

	/** 侧边栏 4 项调试可视化开关 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Debug")
	FTcnDemoDebugOptions DebugOptions;

#pragma endregion

private:
	struct FUnitVisualEntry
	{
		TObjectPtr<USceneComponent> RootComp = nullptr;
		TObjectPtr<UStaticMeshComponent> BodyComp = nullptr;
		TObjectPtr<UStaticMeshComponent> HeadComp = nullptr;
		TObjectPtr<UStaticMeshComponent> WeaponComp = nullptr;
		TObjectPtr<UStaticMeshComponent> ShieldComp = nullptr;
		TObjectPtr<UMaterialInstanceDynamic> TeamMid = nullptr;
		FLinearColor BaseTeamColor = FLinearColor::White;
	};

	struct FWallVisualEntry
	{
		TObjectPtr<UStaticMeshComponent> BodyComp = nullptr;
		TObjectPtr<UStaticMeshComponent> CapComp = nullptr;
		TObjectPtr<UMaterialInstanceDynamic> BodyMid = nullptr;
		TObjectPtr<UMaterialInstanceDynamic> CapMid = nullptr;
	};

	void EnsureBasicAssetsLoaded();
	UMaterialInstanceDynamic* CreateColorMid(const FLinearColor& Color);
	UStaticMeshComponent* CreateProceduralMeshComponent(USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Material);

	void BuildFloorMesh();
	void RebuildStaticObstacleMeshes();
	void ClearAllUnitVisuals();
	void ClearAllWallVisuals();
	void CreateUnitVisual(const FTcnDemoUnitState& Unit);
	void SyncUnitVisuals();
	void SyncDynamicWallVisuals();
	void SyncProjectileVisuals();
	void DrawArenaGridAndEffects() const;
	void DrawDebugOverlays() const;
	void MountDemoHud();
	void UnmountDemoHud();

	UPROPERTY(VisibleAnywhere, Category = "TcnDemo")
	TObjectPtr<USceneComponent> ArenaRoot = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CubeMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CylinderMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> SphereMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> ConeMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> PlaneMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BaseShapeMaterial = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MetalMid = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DarkMid = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BladeMid = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RockMid = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RockCapMid = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BlueProjMid = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RedProjMid = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> FloorMeshComp = nullptr;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ObstacleMeshComps;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ProjectilePool;

	TMap<int32, FUnitVisualEntry> UnitVisuals;
	TMap<uint32, FWallVisualEntry> WallVisualMap;

	FTcnDemoCombatRules CombatRules;
	double FixedAccumulator = 0.0;
	TSharedPtr<STcnDemoHudWidget> HudWidget;
	TSharedPtr<SWidget> HudViewportContainer;
};

#pragma endregion

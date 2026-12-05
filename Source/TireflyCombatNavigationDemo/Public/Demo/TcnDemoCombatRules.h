// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Demo/TcnDemoTypes.h"
#include "Types/TcnHandles.h"
#include "Types/TcnNavTypes.h"

class UTcnNavSubsystem;

#pragma region CombatRules

/**
 * Demo 战斗与技能规则驱动器：
 * 严格作为外部宿主，仅通过 UTcnNavSubsystem 公共 API 与 TCN 交互，
 * 100% 复刻 lac-nav-3d-demo 的三兵种属性、普攻弹道、满蓝三技能、热调与 RTS 指令。
 */
class TIREFLYCOMBATNAVIGATIONDEMO_API FTcnDemoCombatRules
{
public:
	FTcnDemoCombatRules();

	/** 初始化并绑定目标 UTcnNavSubsystem 与棋盘世界原点 */
	void Initialize(UTcnNavSubsystem* InSubsystem, const FVector& InBoardOrigin);

	/** 销毁当前持有的导航世界 */
	void Shutdown();

	/** 载入 6 大预设场景之一 */
	void LoadScenario(ETcnDemoScenarioId ScenarioId, bool bKeepTeamStats = true);

	/** 开始测试（保存布阵快照并下达红蓝双方对冲 AttackMove） */
	void StartTest();

	/** 暂停测试 */
	void PauseTest();

	/** 继续测试 */
	void ResumeTest();

	/** 重置回最近保存的布阵快照 */
	void ResetTest();

	/** 推进单帧 30Hz 确定性逻辑（含战斗/技能/弹道 + UTcnNavSubsystem::StepNavWorldFixedFrame） */
	void StepLogicFrame();

	/** 仅在渲染帧推进瞬态视觉特效计时 */
	void TickVisualEffects(double DeltaTime);

	/** 在指定世界坐标添加一个单位 */
	int32 SpawnUnitAtWorld(ETcnDemoTeam Team, ETcnDemoArchetype Archetype, const FVector2D& WorldPos, bool bSelectOnlyNew = false);

	/** 按默认阵营安全随机位置添加一个单位（复刻侧边栏添加按钮） */
	int32 SpawnUnitDefaultPosition(ETcnDemoTeam Team, ETcnDemoArchetype Archetype);

	/** 删除当前所有选中单位 */
	void DeleteSelectedUnits();

	/** 清除选中状态 */
	void ClearSelection();

	/** 设置单个单位选中状态 */
	void SetUnitSelected(int32 UnitId, bool bSelected);

	/** 选中所有同阵营同兵种的存活单位（双击逻辑） */
	void SelectSameTeamAndArchetype(int32 ReferenceUnitId);

	/** 下达编队指令（Setup 态直接平移布阵并保存快照；Running/Paused 态下达 RTS 指令） */
	void IssueGroupOrder(
		const TArray<int32>& SelectedUnitIds,
		ETcnDemoUnitOrder OrderType,
		const FVector2D& TargetWorldPos,
		int32 TargetUnitId = INDEX_NONE);

	/** 实时更新导航热调参数并下发到 UTcnNavSubsystem（绝不重置复核计时） */
	void ApplyTuning(const FTcnNavTuningParams& NewTuning);

	/** 恢复整合默认热调参数 */
	void RestoreDefaultTuning();

	/** 一键退化纯 WC3 模式（MinWait=0, MaxWait=0, BackPenalty=6, RevisitPenalty=0, PathSwitchMargin=0） */
	void ApplyPureWc3Tuning();

	/** 修改指定阵营与兵种的属性，并立刻同步到所有匹配存活单位与 TCN 动态属性 */
	void UpdateTeamUnitStats(ETcnDemoTeam Team, ETcnDemoArchetype Archetype, const FTcnDemoUnitStats& NewStats);

	/** 将当前单位与障碍保存为重置快照 */
	void SaveCurrentLayout();

	// --- 只读查询接口 ---

	FTcnNavWorldHandle GetWorldHandle() const { return WorldHandle; }
	const FVector& GetBoardOrigin() const { return BoardOrigin; }
	ETcnDemoSimMode GetSimMode() const { return SimMode; }
	ETcnDemoScenarioId GetCurrentScenarioId() const { return CurrentScenarioId; }
	bool HasWinner() const { return bHasWinner; }
	bool IsDraw() const { return bIsDraw; }
	ETcnDemoTeam GetWinnerTeam() const { return WinnerTeam; }
	const FTcnNavTuningParams& GetTuning() const { return Tuning; }
	const FTcnDemoTeamStats& GetTeamStats(ETcnDemoTeam Team) const;
	const TArray<FTcnDemoObstacleRect>& GetStaticObstacles() const { return StaticObstacles; }
	const TArray<FTcnDemoUnitState>& GetUnits() const { return Units; }
	const TArray<FTcnDemoProjectile>& GetProjectiles() const { return Projectiles; }
	const TArray<FTcnDemoWallVisual>& GetWallVisuals() const { return WallVisuals; }
	const TArray<FTcnDemoVfxEvent>& GetVfxEvents() const { return VfxEvents; }
	const FTcnDemoMetrics& GetMetrics() const { return Metrics; }

	/** 获取存活计数 */
	void GetAliveCounts(int32& OutBlueAlive, int32& OutRedAlive) const;

	/** 获取当前全部选中的存活单位 ID */
	TArray<int32> GetSelectedUnitIds() const;

	/** 按 UnitId 查找单位 */
	const FTcnDemoUnitState* FindUnitById(int32 UnitId) const;
	FTcnDemoUnitState* FindUnitById(int32 UnitId);

	/** 按导航句柄查找单位 */
	FTcnDemoUnitState* FindUnitByHandle(FTcnUnitHandle Handle);

	/** 查询单位当前渲染插值位姿（通过 UTcnNavSubsystem） */
	bool GetUnitInterpolatedPose(int32 UnitId, FTcnUnitInterpolatedPose& OutPose) const;

	/** 查询单位当前逻辑快照（通过 UTcnNavSubsystem） */
	bool GetUnitNavSnapshot(int32 UnitId, FTcnUnitNavSnapshot& OutSnapshot) const;

	/** 查询导航世界诊断统计 */
	FTcnWorldDiagnostics GetNavDiagnostics() const;

	/** 获取逻辑帧计数与逻辑时间 */
	int32 GetFrameCount() const;
	double GetSimTime() const;

private:
	struct FTcnDemoRng
	{
		uint32 State = 20261203u;

		void Reset(uint32 Seed = 20261203u)
		{
			State = (Seed != 0u) ? Seed : 1u;
		}

		uint32 NextU32()
		{
			uint32 X = State;
			X ^= (X << 13);
			X ^= (X >> 17);
			X ^= (X << 5);
			State = (X != 0u) ? X : 1u;
			return State;
		}

		double NextFloat01()
		{
			return static_cast<double>(NextU32()) / 4294967295.0;
		}

		int32 NextInt(int32 ExclusiveMax)
		{
			return (ExclusiveMax > 0) ? static_cast<int32>(NextU32() % static_cast<uint32>(ExclusiveMax)) : 0;
		}
	};

	struct FSavedLayout
	{
		TArray<FTcnDemoObstacleRect> Obstacles;
		TArray<FTcnDemoUnitSpawnSpec> Units;
		bool bValid = false;
	};

	void RebuildNavWorld();
	FTcnUnitSpawnParams MakeNavSpawnParams(ETcnDemoTeam Team, ETcnDemoArchetype Archetype, const FVector2D& WorldPos, const FTcnDemoUnitStats& Stats) const;
	bool TryCastSkill(FTcnDemoUnitState& Unit, const FTcnUnitNavSnapshot& SelfSnap);
	void PerformAttack(FTcnDemoUnitState& Attacker, const FTcnUnitNavSnapshot& AttackerSnap, FTcnDemoUnitState& Target, const FTcnUnitNavSnapshot& TargetSnap);
	void ApplyDamage(ETcnDemoTeam AttackerTeam, FTcnDemoUnitState& Target, double DamageAmount);
	void GainMana(FTcnDemoUnitState& Unit, double Amount);
	void UpdateProjectiles();
	void UpdateWallVisuals();
	void EmitVfx(const FTcnDemoVfxEvent& Event);

	TWeakObjectPtr<UTcnNavSubsystem> NavSubsystem;
	FTcnNavWorldHandle WorldHandle;
	FVector BoardOrigin = FVector::ZeroVector;

	ETcnDemoSimMode SimMode = ETcnDemoSimMode::Setup;
	ETcnDemoScenarioId CurrentScenarioId = ETcnDemoScenarioId::Dense32v32;
	bool bHasWinner = false;
	bool bIsDraw = false;
	ETcnDemoTeam WinnerTeam = ETcnDemoTeam::Blue;

	FTcnNavTuningParams Tuning;
	FTcnDemoTeamStats BlueTeamStats;
	FTcnDemoTeamStats RedTeamStats;
	FSavedLayout SavedLayout;

	TArray<FTcnDemoObstacleRect> StaticObstacles;
	TArray<FTcnDemoUnitState> Units;
	TArray<FTcnDemoProjectile> Projectiles;
	TArray<FTcnDemoWallVisual> WallVisuals;
	TArray<FTcnDemoVfxEvent> VfxEvents;
	FTcnDemoMetrics Metrics;
	FTcnDemoRng Rng;
	int32 NextUnitId = 1;
};

#pragma endregion

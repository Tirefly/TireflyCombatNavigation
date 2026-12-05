// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Demo/TcnDemoTypes.h"

#pragma region ScenarioFactory

/** 6 大验收压测场景构造器（100% 复刻 lac-nav-3d-demo/src/presets.js） */
class TIREFLYCOMBATNAVIGATIONDEMO_API FTcnDemoScenarioFactory
{
public:
	/** 按场景 ID 构建完整静态障碍与单位出生定义 */
	static FTcnDemoScenarioDef BuildScenario(ETcnDemoScenarioId ScenarioId);

	/** 获取全部 6 个场景 ID 的有序列表 */
	static TArray<ETcnDemoScenarioId> GetAllScenarioIds();

	/** 获取场景显示名称 */
	static FString GetScenarioDisplayName(ETcnDemoScenarioId ScenarioId);

	/** 获取场景说明文本 */
	static FString GetScenarioDescription(ETcnDemoScenarioId ScenarioId);

	/** 获取兵种中文显示名 */
	static FString GetArchetypeDisplayName(ETcnDemoArchetype Archetype);

	/** 获取阵营中文显示名 */
	static FString GetTeamDisplayName(ETcnDemoTeam Team);
};

#pragma endregion

// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#pragma region BenchmarkScenarios

/** 测试夹具专用兵种枚举（仅限 Debug 测试模块，核心导航模块零宿主词汇） */
enum class ETcnBenchmarkArchetype : uint8
{
	Tank = 0,
	Melee,
	Ranged,
};

/** 静态障碍矩形（细栅格坐标，闭区间 [MinX..MaxX] x [MinY..MaxY]） */
struct FTcnBenchmarkObstacleRect
{
	int32 MinX = 0;
	int32 MinY = 0;
	int32 MaxX = 0;
	int32 MaxY = 0;
};

/** 场景单位出生定义 */
struct FTcnBenchmarkUnitSpawn
{
	/** 0 = Blue(+X), 1 = Red(-X) */
	int32 Team = 0;
	ETcnBenchmarkArchetype Archetype = ETcnBenchmarkArchetype::Melee;
	double X = 0.0;
	double Y = 0.0;
	/** 仅 dense32v32 用于标记中后排（Col >= 1）首帧误绕检查 */
	bool bIsMidOrBackRow = false;
};

/** 压测场景定义（纯 C++ 数据，无资产依赖） */
struct FTcnBenchmarkScenarioDef
{
	FString Id;
	TArray<FTcnBenchmarkObstacleRect> Obstacles;
	TArray<FTcnBenchmarkUnitSpawn> Units;
};

/** 6 大基准压测场景构造器（100% 移植自 presets.js） */
class FTcnBenchmarkScenarios
{
public:
	static FTcnBenchmarkScenarioDef BuildDense32v32();
	static FTcnBenchmarkScenarioDef BuildStandard();
	static FTcnBenchmarkScenarioDef BuildSymmetricBypass();
	static FTcnBenchmarkScenarioDef BuildDeadlockEscape();
	static FTcnBenchmarkScenarioDef BuildCorridor();
	static FTcnBenchmarkScenarioDef BuildWedge();
};

#pragma endregion

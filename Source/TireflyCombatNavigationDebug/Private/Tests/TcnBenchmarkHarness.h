// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Tests/TcnBenchmarkScenarios.h"

#pragma region BenchmarkHarness

/** 单场景 3600 帧压测红线与运行统计结果 */
struct FTcnBenchmarkResult
{
	FString ScenarioId;
	int32 FramesExecuted = 0;
	int32 WallOverlapCount = 0;
	int32 MaxGhostFootprintCount = 0;
	int32 NaNErrorCount = 0;
	int32 LandingAdjustmentCount = 0;
	int32 Frame1MidRowFalseBypassCount = 0;
	int32 BypassSideFlipCount = 0;
	int32 RetreatReviewTriggers = 0;
	int32 EscapeRetargetTriggers = 0;
	int32 LocalAStarCalls = 0;
	int32 MacroAStarCalls = 0;
	int32 BlueAlive = 0;
	int32 RedAlive = 0;
	int32 SkillCasts = 0;
	bool bFinishedEarly = false;
};

/** 仅限 Debug 测试的极简宿主战斗驱动器（将业务循环与纯内核完全解耦） */
class FTcnBenchmarkHarness
{
public:
	static FTcnBenchmarkResult RunScenario(const FTcnBenchmarkScenarioDef& Scenario, int32 TargetFrames = 3600);
};

#pragma endregion

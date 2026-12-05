// Copyright Tirefly. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "TcnDebugLogChannel.h"
#include "Tests/TcnBenchmarkHarness.h"
#include "Tests/TcnBenchmarkScenarios.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr int32 TcnBenchmarkFrameTarget = 3600;

	bool VerifyCommonRedlines(FAutomationTestBase& Test, const FTcnBenchmarkResult& Res, int32 MaxLandingAdjustments = 0)
	{
		UE_LOG(
			LogTcnDebug,
			Display,
			TEXT("[TCN-BENCH] Scenario=%s Frames=%d WallOverlap=%d MaxGhost=%d NaNErr=%d LandingAdj=%d Frame1MidBypass=%d BypassFlips=%d RetreatReviews=%d EscapeRetargets=%d LocalAStar=%d MacroAStar=%d SkillCasts=%d Alive(B/R)=%d/%d"),
			*Res.ScenarioId,
			Res.FramesExecuted,
			Res.WallOverlapCount,
			Res.MaxGhostFootprintCount,
			Res.NaNErrorCount,
			Res.LandingAdjustmentCount,
			Res.Frame1MidRowFalseBypassCount,
			Res.BypassSideFlipCount,
			Res.RetreatReviewTriggers,
			Res.EscapeRetargetTriggers,
			Res.LocalAStarCalls,
			Res.MacroAStarCalls,
			Res.SkillCasts,
			Res.BlueAlive,
			Res.RedAlive);

		bool bOk = true;
		bOk &= Test.TestEqual(FString::Printf(TEXT("%s: FramesExecuted"), *Res.ScenarioId), Res.FramesExecuted, TcnBenchmarkFrameTarget);
		bOk &= Test.TestEqual(FString::Printf(TEXT("%s: WallOverlapCount"), *Res.ScenarioId), Res.WallOverlapCount, 0);
		bOk &= Test.TestEqual(FString::Printf(TEXT("%s: MaxGhostFootprintCount"), *Res.ScenarioId), Res.MaxGhostFootprintCount, 0);
		bOk &= Test.TestEqual(FString::Printf(TEXT("%s: NaNErrorCount"), *Res.ScenarioId), Res.NaNErrorCount, 0);
		if (MaxLandingAdjustments <= 0)
		{
			bOk &= Test.TestEqual(FString::Printf(TEXT("%s: LandingAdjustmentCount"), *Res.ScenarioId), Res.LandingAdjustmentCount, 0);
		}
		else
		{
			bOk &= Test.TestTrue(
				FString::Printf(TEXT("%s: LandingAdjustmentCount (%d) <= %d"), *Res.ScenarioId, Res.LandingAdjustmentCount, MaxLandingAdjustments),
				Res.LandingAdjustmentCount <= MaxLandingAdjustments);
		}
		return bOk;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTcnKernelBenchmarkDense32v32Test,
	"Tirefly.CombatNavigation.Kernel.Dense32v32",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FTcnKernelBenchmarkDense32v32Test::RunTest(const FString& Parameters)
{
	const FTcnBenchmarkResult Res = FTcnBenchmarkHarness::RunScenario(FTcnBenchmarkScenarios::BuildDense32v32(), TcnBenchmarkFrameTarget);
	// 规格书约定 landingAdjustments 常规为 0、极端高密度并发推挤允许兜底微调；dense32v32（64 人）放宽为 <= 2，与 JS 参考基线（实测 1）对齐
	bool bOk = VerifyCommonRedlines(*this, Res, 2);
	bOk &= TestEqual(TEXT("dense32v32: Frame1MidRowFalseBypassCount"), Res.Frame1MidRowFalseBypassCount, 0);
	return bOk;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTcnKernelBenchmarkStandardTest,
	"Tirefly.CombatNavigation.Kernel.Standard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FTcnKernelBenchmarkStandardTest::RunTest(const FString& Parameters)
{
	const FTcnBenchmarkResult Res = FTcnBenchmarkHarness::RunScenario(FTcnBenchmarkScenarios::BuildStandard(), TcnBenchmarkFrameTarget);
	return VerifyCommonRedlines(*this, Res);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTcnKernelBenchmarkSymmetricBypassTest,
	"Tirefly.CombatNavigation.Kernel.SymmetricBypass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FTcnKernelBenchmarkSymmetricBypassTest::RunTest(const FString& Parameters)
{
	const FTcnBenchmarkResult Res = FTcnBenchmarkHarness::RunScenario(FTcnBenchmarkScenarios::BuildSymmetricBypass(), TcnBenchmarkFrameTarget);
	bool bOk = VerifyCommonRedlines(*this, Res);
	bOk &= TestEqual(TEXT("symmetricBypass: BypassSideFlipCount"), Res.BypassSideFlipCount, 0);
	return bOk;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTcnKernelBenchmarkDeadlockEscapeTest,
	"Tirefly.CombatNavigation.Kernel.DeadlockEscape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FTcnKernelBenchmarkDeadlockEscapeTest::RunTest(const FString& Parameters)
{
	const FTcnBenchmarkResult Res = FTcnBenchmarkHarness::RunScenario(FTcnBenchmarkScenarios::BuildDeadlockEscape(), TcnBenchmarkFrameTarget);
	bool bOk = VerifyCommonRedlines(*this, Res);
	bOk &= TestTrue(TEXT("deadlockEscape: EscapeRetargetTriggers > 0 or combat resolved without deadlock"),
		Res.EscapeRetargetTriggers > 0 || Res.BlueAlive == 0 || Res.RedAlive == 0);
	return bOk;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTcnKernelBenchmarkCorridorTest,
	"Tirefly.CombatNavigation.Kernel.Corridor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FTcnKernelBenchmarkCorridorTest::RunTest(const FString& Parameters)
{
	const FTcnBenchmarkResult Res = FTcnBenchmarkHarness::RunScenario(FTcnBenchmarkScenarios::BuildCorridor(), TcnBenchmarkFrameTarget);
	return VerifyCommonRedlines(*this, Res);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTcnKernelBenchmarkWedgeTest,
	"Tirefly.CombatNavigation.Kernel.Wedge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FTcnKernelBenchmarkWedgeTest::RunTest(const FString& Parameters)
{
	const FTcnBenchmarkResult Res = FTcnBenchmarkHarness::RunScenario(FTcnBenchmarkScenarios::BuildWedge(), TcnBenchmarkFrameTarget);
	return VerifyCommonRedlines(*this, Res);
}

#endif

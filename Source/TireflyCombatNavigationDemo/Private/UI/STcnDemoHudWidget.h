// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Demo/TcnDemoTypes.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class ATcnDemoArenaActor;

#pragma region DemoHudWidget

/**
 * 纯 C++ 程序化 Slate HUD 与侧边栏（零 .uasset / WBP 依赖）：
 * - 顶部状态与实时指标栏、底部选区详情与快捷键提示、居中胜负横幅；
 * - 右侧 360px 滚动侧边栏：仿真控制/倍速/单步、6 场景切换与增删单位、
 *   6 项热调滑块与默认/纯 WC3 按钮、红蓝三兵种 5 项属性实时配置、4 项调试开关与图例。
 */
class STcnDemoHudWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STcnDemoHudWidget)
	{}
		SLATE_ARGUMENT(TWeakObjectPtr<ATcnDemoArenaActor>, ArenaActor)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 判断鼠标当前是否位于交互侧边栏或展开的下拉菜单上（用于隔离 RTS 视口点击） */
	bool IsPointerOverInteractiveArea() const;

private:
	TSharedRef<SWidget> BuildTopHudBar();
	TSharedRef<SWidget> BuildWinnerBanner();
	TSharedRef<SWidget> BuildBottomSelectionBar();
	TSharedRef<SWidget> BuildSidebar();

	TSharedRef<SWidget> BuildSimControlSection();
	TSharedRef<SWidget> BuildScenarioAndUnitSection();
	TSharedRef<SWidget> BuildTuningSection();
	TSharedRef<SWidget> BuildTeamStatsSection();
	TSharedRef<SWidget> BuildDebugSection();

	TSharedRef<SWidget> BuildSectionCard(const FString& Title, TSharedRef<SWidget> Content);
	TSharedRef<SWidget> BuildTuningSliderRow(
		const FString& Label,
		float MinVal,
		float MaxVal,
		float StepVal,
		TFunction<float()> Getter,
		TFunction<void(float)> Setter,
		TFunction<FText()> ValueTextGetter);
	TSharedRef<SWidget> BuildArchetypeStatCard(ETcnDemoArchetype Archetype);
	TSharedRef<SWidget> BuildStatSpinRow(
		const FString& Label,
		ETcnDemoArchetype Archetype,
		double MinVal,
		double MaxVal,
		double Delta,
		TFunction<double(const FTcnDemoUnitStats&)> Getter,
		TFunction<void(FTcnDemoUnitStats&, double)> Setter);
	TSharedRef<SWidget> BuildDebugCheckRow(
		const FString& Label,
		TFunction<bool()> Getter,
		TFunction<void(bool)> Setter);

	FText GetModeBadgeText() const;
	FSlateColor GetModeBadgeColor() const;
	FText GetAliveCountText() const;
	FText GetSimTimeText() const;
	FText GetTopMetricsText() const;
	FText GetSelectionSummaryText() const;
	FText GetWinnerBannerText() const;
	EVisibility GetWinnerBannerVisibility() const;

	TWeakObjectPtr<ATcnDemoArenaActor> ArenaActor;
	TSharedPtr<SWidget> SidebarRoot;

	TArray<TSharedPtr<ETcnDemoScenarioId>> ScenarioOptions;
	TSharedPtr<ETcnDemoScenarioId> SelectedScenarioOption;

	TArray<TSharedPtr<ETcnDemoTeam>> TeamOptions;
	TSharedPtr<ETcnDemoTeam> SelectedAddTeamOption;

	TArray<TSharedPtr<ETcnDemoArchetype>> ArchetypeOptions;
	TSharedPtr<ETcnDemoArchetype> SelectedAddArchOption;

	ETcnDemoTeam SelectedStatsTeam = ETcnDemoTeam::Blue;
};

#pragma endregion

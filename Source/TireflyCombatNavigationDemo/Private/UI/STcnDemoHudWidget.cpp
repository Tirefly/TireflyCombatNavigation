// Copyright Tirefly. All Rights Reserved.

#include "UI/STcnDemoHudWidget.h"

#include "Demo/TcnDemoArenaActor.h"
#include "Demo/TcnDemoCombatRules.h"
#include "Demo/TcnDemoScenarioFactory.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FSlateBrush* GetSolidBrush()
	{
		return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	}

	FSlateFontInfo MakeFont(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}
}

void STcnDemoHudWidget::Construct(const FArguments& InArgs)
{
	ArenaActor = InArgs._ArenaActor;

	for (ETcnDemoScenarioId Id : FTcnDemoScenarioFactory::GetAllScenarioIds())
	{
		TSharedPtr<ETcnDemoScenarioId> Item = MakeShared<ETcnDemoScenarioId>(Id);
		ScenarioOptions.Add(Item);
		if (Id == ETcnDemoScenarioId::Dense32v32)
		{
			SelectedScenarioOption = Item;
		}
	}
	if (!SelectedScenarioOption.IsValid() && ScenarioOptions.Num() > 0)
	{
		SelectedScenarioOption = ScenarioOptions[0];
	}

	TeamOptions.Add(MakeShared<ETcnDemoTeam>(ETcnDemoTeam::Blue));
	TeamOptions.Add(MakeShared<ETcnDemoTeam>(ETcnDemoTeam::Red));
	SelectedAddTeamOption = TeamOptions[0];

	ArchetypeOptions.Add(MakeShared<ETcnDemoArchetype>(ETcnDemoArchetype::Tank));
	ArchetypeOptions.Add(MakeShared<ETcnDemoArchetype>(ETcnDemoArchetype::Melee));
	ArchetypeOptions.Add(MakeShared<ETcnDemoArchetype>(ETcnDemoArchetype::Ranged));
	SelectedAddArchOption = ArchetypeOptions[1];

	ChildSlot
	[
		SNew(SHorizontalBox)
		.Visibility(EVisibility::SelfHitTestInvisible)

		// 左侧主视口叠加层（顶部状态/指标 + 居中胜负横幅 + 底部选区详情）
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			SNew(SOverlay)
			.Visibility(EVisibility::SelfHitTestInvisible)

			+ SOverlay::Slot()
			.VAlign(VAlign_Top)
			.HAlign(HAlign_Fill)
			.Padding(10.0f)
			[
				BuildTopHudBar()
			]

			+ SOverlay::Slot()
			.VAlign(VAlign_Center)
			.HAlign(HAlign_Center)
			[
				BuildWinnerBanner()
			]

			+ SOverlay::Slot()
			.VAlign(VAlign_Bottom)
			.HAlign(HAlign_Fill)
			.Padding(10.0f)
			[
				BuildBottomSelectionBar()
			]
		]

		// 右侧 360px 滚动控制侧边栏
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			BuildSidebar()
		]
	];
}

bool STcnDemoHudWidget::IsPointerOverInteractiveArea() const
{
	if (SidebarRoot.IsValid() && SidebarRoot->IsHovered())
	{
		return true;
	}
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().AnyMenusVisible())
	{
		return true;
	}
	return false;
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildTopHudBar()
{
	return SNew(SBorder)
		.Visibility(EVisibility::SelfHitTestInvisible)
		.BorderImage(GetSolidBrush())
		.BorderBackgroundColor(FLinearColor(0.04f, 0.06f, 0.10f, 0.78f))
		.Padding(FMargin(10.0f, 6.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 12.0f, 0.0f)
				[
					SNew(SBorder)
					.BorderImage(GetSolidBrush())
					.BorderBackgroundColor_Lambda([this]() { return GetModeBadgeColor(); })
					.Padding(FMargin(8.0f, 2.0f))
					[
						SNew(STextBlock)
						.Text_Lambda([this]() { return GetModeBadgeText(); })
						.Font(MakeFont(10, true))
						.ColorAndOpacity(FLinearColor::White)
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 14.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return GetAliveCountText(); })
					.Font(MakeFont(10, true))
					.ColorAndOpacity(FLinearColor(0.92f, 0.95f, 1.0f, 1.0f))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return GetSimTimeText(); })
					.Font(MakeFont(10, false))
					.ColorAndOpacity(FLinearColor(0.76f, 0.84f, 0.94f, 1.0f))
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return GetTopMetricsText(); })
				.Font(MakeFont(9, false))
				.ColorAndOpacity(FLinearColor(0.70f, 0.80f, 0.90f, 1.0f))
				.AutoWrapText(true)
			]
		];
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildWinnerBanner()
{
	return SNew(SBorder)
		.Visibility_Lambda([this]() { return GetWinnerBannerVisibility(); })
		.BorderImage(GetSolidBrush())
		.BorderBackgroundColor(FLinearColor(0.06f, 0.09f, 0.14f, 0.90f))
		.Padding(FMargin(28.0f, 16.0f))
		[
			SNew(STextBlock)
			.Text_Lambda([this]() { return GetWinnerBannerText(); })
			.Font(MakeFont(16, true))
			.ColorAndOpacity(FLinearColor(1.0f, 0.88f, 0.42f, 1.0f))
			.Justification(ETextJustify::Center)
		];
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildBottomSelectionBar()
{
	return SNew(SVerticalBox)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SBorder)
			.Visibility(EVisibility::SelfHitTestInvisible)
			.BorderImage(GetSolidBrush())
			.BorderBackgroundColor(FLinearColor(0.04f, 0.06f, 0.10f, 0.78f))
			.Padding(FMargin(10.0f, 6.0f))
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return GetSelectionSummaryText(); })
				.Font(MakeFont(9, false))
				.ColorAndOpacity(FLinearColor(0.90f, 0.94f, 1.0f, 1.0f))
				.AutoWrapText(true)
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SBorder)
			.Visibility(EVisibility::SelfHitTestInvisible)
			.BorderImage(GetSolidBrush())
			.BorderBackgroundColor(FLinearColor(0.03f, 0.05f, 0.08f, 0.66f))
			.Padding(FMargin(8.0f, 3.0f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("左键点选/框选 · 双击选同兵种 · 右键布阵/移动/集火 · A 攻击移动 · H 停驻 · S 停止 · Del 删除 · 中键/方向键拖屏 · 滚轮缩放 · Space 复位镜头")))
				.Font(MakeFont(8, false))
				.ColorAndOpacity(FLinearColor(0.68f, 0.76f, 0.86f, 1.0f))
				.AutoWrapText(true)
			]
		];
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildSidebar()
{
	TSharedRef<SWidget> Root = SNew(SBox)
		.WidthOverride(360.0f)
		[
			SNew(SBorder)
			.Visibility(EVisibility::Visible)
			.BorderImage(GetSolidBrush())
			.BorderBackgroundColor(FLinearColor(0.05f, 0.07f, 0.11f, 0.92f))
			.Padding(FMargin(10.0f))
			[
				SNew(SScrollBox)

				+ SScrollBox::Slot()
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("TCN 3D 导航与避障 · 新基线")))
						.Font(MakeFont(12, true))
						.ColorAndOpacity(FLinearColor(0.95f, 0.97f, 1.0f, 1.0f))
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 2.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("满100蓝释技 · 肉盾击退300 · 近战跳背 · 远程前50%筑200×50墙(8s)")))
						.Font(MakeFont(8, false))
						.ColorAndOpacity(FLinearColor(0.62f, 0.72f, 0.84f, 1.0f))
						.AutoWrapText(true)
					]
				]

				+ SScrollBox::Slot()
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					BuildSimControlSection()
				]

				+ SScrollBox::Slot()
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					BuildScenarioAndUnitSection()
				]

				+ SScrollBox::Slot()
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					BuildTuningSection()
				]

				+ SScrollBox::Slot()
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					BuildTeamStatsSection()
				]

				+ SScrollBox::Slot()
				[
					BuildDebugSection()
				]
			]
		];

	SidebarRoot = Root;
	return Root;
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildSectionCard(const FString& Title, TSharedRef<SWidget> Content)
{
	return SNew(SBorder)
		.BorderImage(GetSolidBrush())
		.BorderBackgroundColor(FLinearColor(0.09f, 0.12f, 0.18f, 0.90f))
		.Padding(FMargin(8.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Title))
				.Font(MakeFont(9, true))
				.ColorAndOpacity(FLinearColor(0.84f, 0.90f, 0.98f, 1.0f))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				Content
			]
		];
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildSimControlSection()
{
	auto MakeSpeedChip = [this](double SpeedVal, const FString& Label) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonColorAndOpacity_Lambda([this, SpeedVal]()
			{
				const ATcnDemoArenaActor* Arena = ArenaActor.Get();
				const bool bActive = Arena && FMath::IsNearlyEqual(Arena->GetTimeScale(), SpeedVal, 0.01);
				return bActive ? FLinearColor(0.18f, 0.52f, 0.96f, 1.0f) : FLinearColor(0.16f, 0.20f, 0.28f, 1.0f);
			})
			.OnClicked_Lambda([this, SpeedVal]()
			{
				if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
				{
					Arena->SetTimeScale(SpeedVal);
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(MakeFont(8, false))
				.Justification(ETextJustify::Center)
			];
	};

	return BuildSectionCard(TEXT("仿真控制"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 6.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(FLinearColor(0.16f, 0.54f, 0.94f, 1.0f))
				.OnClicked_Lambda([this]()
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						Arena->StartTest();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("开始测试")))
					.Font(MakeFont(9, true))
					.Justification(ETextJustify::Center)
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.IsEnabled_Lambda([this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					if (!Arena) { return false; }
					const ETcnDemoSimMode Mode = Arena->GetCombatRules().GetSimMode();
					return Mode == ETcnDemoSimMode::Running || Mode == ETcnDemoSimMode::Paused;
				})
				.OnClicked_Lambda([this]()
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						if (Arena->GetCombatRules().GetSimMode() == ETcnDemoSimMode::Running)
						{
							Arena->PauseTest();
						}
						else
						{
							Arena->ResumeTest();
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						const ATcnDemoArenaActor* Arena = ArenaActor.Get();
						const bool bPaused = Arena && Arena->GetCombatRules().GetSimMode() == ETcnDemoSimMode::Paused;
						return FText::FromString(bPaused ? TEXT("继续") : TEXT("暂停"));
					})
					.Font(MakeFont(9, false))
					.Justification(ETextJustify::Center)
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(FLinearColor(0.76f, 0.24f, 0.24f, 1.0f))
				.OnClicked_Lambda([this]()
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						Arena->ResetTest();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("重置")))
					.Font(MakeFont(9, false))
					.Justification(ETextJustify::Center)
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.IsEnabled_Lambda([this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					if (!Arena) { return false; }
					const ETcnDemoSimMode Mode = Arena->GetCombatRules().GetSimMode();
					return Mode == ETcnDemoSimMode::Setup || Mode == ETcnDemoSimMode::Paused;
				})
				.OnClicked_Lambda([this]()
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						Arena->StepSingleFrame();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("单步")))
					.Font(MakeFont(9, false))
				]
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("运行速度")))
				.Font(MakeFont(8, false))
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.MinValue(0.25f)
				.MaxValue(4.0f)
				.StepSize(0.25f)
				.Value_Lambda([this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return Arena ? static_cast<float>(Arena->GetTimeScale()) : 1.0f;
				})
				.OnValueChanged_Lambda([this](float NewVal)
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						const double Snapped = FMath::RoundToDouble(static_cast<double>(NewVal) * 4.0) / 4.0;
						Arena->SetTimeScale(Snapped);
					}
				})
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(6.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					const double Scale = Arena ? Arena->GetTimeScale() : 1.0;
					return FText::FromString(FString::Printf(TEXT("%.2fx"), Scale));
				})
				.Font(MakeFont(8, true))
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 3.0f, 0.0f) [ MakeSpeedChip(0.25, TEXT("0.25x")) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 3.0f, 0.0f) [ MakeSpeedChip(0.5, TEXT("0.5x")) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 3.0f, 0.0f) [ MakeSpeedChip(1.0, TEXT("1x")) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 3.0f, 0.0f) [ MakeSpeedChip(2.0, TEXT("2x")) ]
			+ SHorizontalBox::Slot().FillWidth(1.0f) [ MakeSpeedChip(4.0, TEXT("4x")) ]
		]
	);
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildScenarioAndUnitSection()
{
	return BuildSectionCard(TEXT("6 大验收压测场景与增删单位"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SComboBox<TSharedPtr<ETcnDemoScenarioId>>)
				.OptionsSource(&ScenarioOptions)
				.InitiallySelectedItem(SelectedScenarioOption)
				.OnGenerateWidget_Lambda([](TSharedPtr<ETcnDemoScenarioId> Item)
				{
					const FString Name = Item.IsValid() ? FTcnDemoScenarioFactory::GetScenarioDisplayName(*Item) : TEXT("");
					return SNew(STextBlock).Text(FText::FromString(Name)).Font(MakeFont(8, false));
				})
				.OnSelectionChanged_Lambda([this](TSharedPtr<ETcnDemoScenarioId> Item, ESelectInfo::Type)
				{
					if (Item.IsValid())
					{
						SelectedScenarioOption = Item;
					}
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						const FString Name = SelectedScenarioOption.IsValid()
							? FTcnDemoScenarioFactory::GetScenarioDisplayName(*SelectedScenarioOption)
							: TEXT("选择场景");
						return FText::FromString(Name);
					})
					.Font(MakeFont(8, false))
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.OnClicked_Lambda([this]()
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						if (SelectedScenarioOption.IsValid())
						{
							Arena->LoadScenario(*SelectedScenarioOption, true);
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("载入")))
					.Font(MakeFont(8, true))
				]
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 8.0f)
		[
			SNew(STextBlock)
			.Text_Lambda([this]()
			{
				const ETcnDemoScenarioId Id = SelectedScenarioOption.IsValid()
					? *SelectedScenarioOption
					: ETcnDemoScenarioId::Dense32v32;
				return FText::FromString(FTcnDemoScenarioFactory::GetScenarioDescription(Id));
			})
			.Font(MakeFont(8, false))
			.ColorAndOpacity(FLinearColor(0.66f, 0.74f, 0.84f, 1.0f))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(0.9f)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SComboBox<TSharedPtr<ETcnDemoTeam>>)
				.OptionsSource(&TeamOptions)
				.InitiallySelectedItem(SelectedAddTeamOption)
				.OnGenerateWidget_Lambda([](TSharedPtr<ETcnDemoTeam> Item)
				{
					const FString Name = Item.IsValid() ? FTcnDemoScenarioFactory::GetTeamDisplayName(*Item) : TEXT("");
					return SNew(STextBlock).Text(FText::FromString(Name)).Font(MakeFont(8, false));
				})
				.OnSelectionChanged_Lambda([this](TSharedPtr<ETcnDemoTeam> Item, ESelectInfo::Type)
				{
					if (Item.IsValid()) { SelectedAddTeamOption = Item; }
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						const FString Name = SelectedAddTeamOption.IsValid()
							? FTcnDemoScenarioFactory::GetTeamDisplayName(*SelectedAddTeamOption)
							: TEXT("蓝方");
						return FText::FromString(Name);
					})
					.Font(MakeFont(8, false))
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.2f)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SComboBox<TSharedPtr<ETcnDemoArchetype>>)
				.OptionsSource(&ArchetypeOptions)
				.InitiallySelectedItem(SelectedAddArchOption)
				.OnGenerateWidget_Lambda([](TSharedPtr<ETcnDemoArchetype> Item)
				{
					const FString Name = Item.IsValid() ? FTcnDemoScenarioFactory::GetArchetypeDisplayName(*Item) : TEXT("");
					return SNew(STextBlock).Text(FText::FromString(Name)).Font(MakeFont(8, false));
				})
				.OnSelectionChanged_Lambda([this](TSharedPtr<ETcnDemoArchetype> Item, ESelectInfo::Type)
				{
					if (Item.IsValid()) { SelectedAddArchOption = Item; }
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						const FString Name = SelectedAddArchOption.IsValid()
							? FTcnDemoScenarioFactory::GetArchetypeDisplayName(*SelectedAddArchOption)
							: TEXT("近战输出");
						return FText::FromString(Name);
					})
					.Font(MakeFont(8, false))
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.OnClicked_Lambda([this]()
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						const ETcnDemoTeam Team = SelectedAddTeamOption.IsValid() ? *SelectedAddTeamOption : ETcnDemoTeam::Blue;
						const ETcnDemoArchetype Arch = SelectedAddArchOption.IsValid() ? *SelectedAddArchOption : ETcnDemoArchetype::Melee;
						Arena->SpawnUnitDefault(Team, Arch);
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("添加")))
					.Font(MakeFont(8, true))
				]
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SButton)
			.OnClicked_Lambda([this]()
			{
				if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
				{
					Arena->DeleteSelectedUnits();
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("删除当前选中单位")))
				.Font(MakeFont(8, false))
				.Justification(ETextJustify::Center)
			]
		]
	);
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildTuningSliderRow(
	const FString& Label,
	float MinVal,
	float MaxVal,
	float StepVal,
	TFunction<float()> Getter,
	TFunction<void(float)> Setter,
	TFunction<FText()> ValueTextGetter)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(112.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(MakeFont(8, false))
				.ColorAndOpacity(FLinearColor(0.84f, 0.88f, 0.94f, 1.0f))
			]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		.Padding(4.0f, 0.0f)
		[
			SNew(SSlider)
			.MinValue(MinVal)
			.MaxValue(MaxVal)
			.StepSize(StepVal)
			.Value_Lambda([Getter]() { return Getter(); })
			.OnValueChanged_Lambda([Setter](float NewVal) { Setter(NewVal); })
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(44.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([ValueTextGetter]() { return ValueTextGetter(); })
				.Font(MakeFont(8, true))
				.Justification(ETextJustify::Right)
			]
		];
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildTuningSection()
{
	return BuildSectionCard(TEXT("整合避障热调参数（实时生效·不重置复核计时）"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
		[
			BuildTuningSliderRow(
				TEXT("MinWait (秒)"), 0.0f, 3.0f, 0.05f,
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return Arena ? static_cast<float>(Arena->GetCombatRules().GetTuning().MinWait) : 1.0f;
				},
				[this](float Val)
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						FTcnNavTuningParams T = Arena->GetCombatRules().GetTuning();
						T.MinWait = FMath::RoundToDouble(static_cast<double>(Val) * 20.0) / 20.0;
						if (T.MaxWait < T.MinWait) { T.MaxWait = T.MinWait; }
						Arena->ApplyTuning(T);
					}
				},
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return FText::FromString(FString::Printf(TEXT("%.2fs"), Arena ? Arena->GetCombatRules().GetTuning().MinWait : 1.0));
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
		[
			BuildTuningSliderRow(
				TEXT("MaxWait (秒)"), 0.0f, 4.0f, 0.05f,
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return Arena ? static_cast<float>(Arena->GetCombatRules().GetTuning().MaxWait) : 1.5f;
				},
				[this](float Val)
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						FTcnNavTuningParams T = Arena->GetCombatRules().GetTuning();
						T.MaxWait = FMath::RoundToDouble(static_cast<double>(Val) * 20.0) / 20.0;
						if (T.MaxWait < T.MinWait) { T.MinWait = T.MaxWait; }
						Arena->ApplyTuning(T);
					}
				},
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return FText::FromString(FString::Printf(TEXT("%.2fs"), Arena ? Arena->GetCombatRules().GetTuning().MaxWait : 1.5));
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
		[
			BuildTuningSliderRow(
				TEXT("绕行承诺帧"), 0.0f, 90.0f, 1.0f,
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return Arena ? static_cast<float>(Arena->GetCombatRules().GetTuning().BypassLockFrames) : 34.0f;
				},
				[this](float Val)
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						FTcnNavTuningParams T = Arena->GetCombatRules().GetTuning();
						T.BypassLockFrames = FMath::RoundToInt(Val);
						Arena->ApplyTuning(T);
					}
				},
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return FText::FromString(FString::Printf(TEXT("%d"), Arena ? Arena->GetCombatRules().GetTuning().BypassLockFrames : 34));
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
		[
			BuildTuningSliderRow(
				TEXT("后退步罚分"), 0.0f, 30.0f, 1.0f,
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return Arena ? static_cast<float>(Arena->GetCombatRules().GetTuning().BackPenalty) : 14.0f;
				},
				[this](float Val)
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						FTcnNavTuningParams T = Arena->GetCombatRules().GetTuning();
						T.BackPenalty = FMath::RoundToInt(Val);
						Arena->ApplyTuning(T);
					}
				},
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return FText::FromString(FString::Printf(TEXT("%d"), Arena ? Arena->GetCombatRules().GetTuning().BackPenalty : 14));
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
		[
			BuildTuningSliderRow(
				TEXT("回访格罚分"), 0.0f, 20.0f, 1.0f,
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return Arena ? static_cast<float>(Arena->GetCombatRules().GetTuning().RevisitPenalty) : 4.0f;
				},
				[this](float Val)
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						FTcnNavTuningParams T = Arena->GetCombatRules().GetTuning();
						T.RevisitPenalty = FMath::RoundToInt(Val);
						Arena->ApplyTuning(T);
					}
				},
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return FText::FromString(FString::Printf(TEXT("%d"), Arena ? Arena->GetCombatRules().GetTuning().RevisitPenalty : 4));
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
		[
			BuildTuningSliderRow(
				TEXT("切路粘性门槛"), 0.0f, 3.0f, 0.1f,
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return Arena ? static_cast<float>(Arena->GetCombatRules().GetTuning().PathSwitchMargin) : 0.5f;
				},
				[this](float Val)
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						FTcnNavTuningParams T = Arena->GetCombatRules().GetTuning();
						T.PathSwitchMargin = FMath::RoundToDouble(static_cast<double>(Val) * 10.0) / 10.0;
						Arena->ApplyTuning(T);
					}
				},
				[this]()
				{
					const ATcnDemoArenaActor* Arena = ArenaActor.Get();
					return FText::FromString(FString::Printf(TEXT("%.1f"), Arena ? Arena->GetCombatRules().GetTuning().PathSwitchMargin : 0.5));
				})
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.OnClicked_Lambda([this]()
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						Arena->RestoreDefaultTuning();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("恢复整合默认")))
					.Font(MakeFont(8, false))
					.Justification(ETextJustify::Center)
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNew(SButton)
				.OnClicked_Lambda([this]()
				{
					if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
					{
						Arena->ApplyPureWc3Tuning();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("退化纯 WC3 (minWait=0)")))
					.Font(MakeFont(8, false))
					.Justification(ETextJustify::Center)
				]
			]
		]
	);
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildStatSpinRow(
	const FString& Label,
	ETcnDemoArchetype Archetype,
	double MinVal,
	double MaxVal,
	double Delta,
	TFunction<double(const FTcnDemoUnitStats&)> Getter,
	TFunction<void(FTcnDemoUnitStats&, double)> Setter)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(68.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(MakeFont(8, false))
				.ColorAndOpacity(FLinearColor(0.76f, 0.82f, 0.90f, 1.0f))
			]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			SNew(SSpinBox<double>)
			.MinValue(MinVal)
			.MaxValue(MaxVal)
			.Delta(Delta)
			.Font(MakeFont(8, false))
			.Value_Lambda([this, Archetype, Getter]()
			{
				const ATcnDemoArenaActor* Arena = ArenaActor.Get();
				if (!Arena) { return 0.0; }
				return Getter(Arena->GetCombatRules().GetTeamStats(SelectedStatsTeam).GetStats(Archetype));
			})
			.OnValueChanged_Lambda([this, Archetype, Setter](double NewVal)
			{
				if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
				{
					FTcnDemoUnitStats Stats = Arena->GetCombatRules().GetTeamStats(SelectedStatsTeam).GetStats(Archetype);
					Setter(Stats, NewVal);
					Arena->UpdateTeamUnitStats(SelectedStatsTeam, Archetype, Stats);
				}
			})
		];
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildArchetypeStatCard(ETcnDemoArchetype Archetype)
{
	return SNew(SBorder)
		.BorderImage(GetSolidBrush())
		.BorderBackgroundColor(FLinearColor(0.06f, 0.08f, 0.13f, 0.88f))
		.Padding(FMargin(6.0f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 3.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FTcnDemoScenarioFactory::GetArchetypeDisplayName(Archetype)))
				.Font(MakeFont(8, true))
				.ColorAndOpacity(FLinearColor(0.88f, 0.93f, 1.0f, 1.0f))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
			[
				BuildStatSpinRow(TEXT("生命 HP"), Archetype, 50.0, 5000.0, 10.0,
					[](const FTcnDemoUnitStats& S) { return S.MaxHp; },
					[](FTcnDemoUnitStats& S, double V) { S.MaxHp = V; })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
			[
				BuildStatSpinRow(TEXT("攻击 DMG"), Archetype, 0.0, 500.0, 2.0,
					[](const FTcnDemoUnitStats& S) { return S.Damage; },
					[](FTcnDemoUnitStats& S, double V) { S.Damage = V; })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
			[
				BuildStatSpinRow(TEXT("攻速 AS"), Archetype, 0.1, 5.0, 0.05,
					[](const FTcnDemoUnitStats& S) { return S.AttackSpeed; },
					[](FTcnDemoUnitStats& S, double V) { S.AttackSpeed = V; })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
			[
				BuildStatSpinRow(TEXT("移速 MS"), Archetype, 50.0, 800.0, 5.0,
					[](const FTcnDemoUnitStats& S) { return S.MoveSpeed; },
					[](FTcnDemoUnitStats& S, double V) { S.MoveSpeed = V; })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
			[
				BuildStatSpinRow(TEXT("射程 RNG"), Archetype, 30.0, 900.0, 5.0,
					[](const FTcnDemoUnitStats& S) { return S.AttackRange; },
					[](FTcnDemoUnitStats& S, double V) { S.AttackRange = V; })
			]
		];
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildTeamStatsSection()
{
	return BuildSectionCard(TEXT("红蓝兵种属性配置（不含防御力）"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 6.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity_Lambda([this]()
				{
					return (SelectedStatsTeam == ETcnDemoTeam::Blue)
						? FLinearColor(0.16f, 0.50f, 0.96f, 1.0f)
						: FLinearColor(0.16f, 0.20f, 0.28f, 1.0f);
				})
				.OnClicked_Lambda([this]()
				{
					SelectedStatsTeam = ETcnDemoTeam::Blue;
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("蓝方部队")))
					.Font(MakeFont(8, true))
					.Justification(ETextJustify::Center)
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity_Lambda([this]()
				{
					return (SelectedStatsTeam == ETcnDemoTeam::Red)
						? FLinearColor(0.88f, 0.24f, 0.24f, 1.0f)
						: FLinearColor(0.16f, 0.20f, 0.28f, 1.0f);
				})
				.OnClicked_Lambda([this]()
				{
					SelectedStatsTeam = ETcnDemoTeam::Red;
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("红方部队")))
					.Font(MakeFont(8, true))
					.Justification(ETextJustify::Center)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f) [ BuildArchetypeStatCard(ETcnDemoArchetype::Tank) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f) [ BuildArchetypeStatCard(ETcnDemoArchetype::Melee) ]
		+ SVerticalBox::Slot().AutoHeight() [ BuildArchetypeStatCard(ETcnDemoArchetype::Ranged) ]
	);
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildDebugCheckRow(
	const FString& Label,
	TFunction<bool()> Getter,
	TFunction<void(bool)> Setter)
{
	return SNew(SCheckBox)
		.IsChecked_Lambda([Getter]() { return Getter() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([Setter](ECheckBoxState NewState) { Setter(NewState == ECheckBoxState::Checked); })
		[
			SNew(STextBlock)
			.Text(FText::FromString(Label))
			.Font(MakeFont(8, false))
			.ColorAndOpacity(FLinearColor(0.86f, 0.90f, 0.96f, 1.0f))
		];
}

TSharedRef<SWidget> STcnDemoHudWidget::BuildDebugSection()
{
	return BuildSectionCard(TEXT("底层机制可视化调试（Demo 自绘·零 Debug 模块依赖）"),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
		[
			BuildDebugCheckRow(
				TEXT("局部 A* 绕行路径"),
				[this]() { const ATcnDemoArenaActor* A = ArenaActor.Get(); return A && A->GetDebugOptions().bShowPaths; },
				[this](bool bOn) { if (ATcnDemoArenaActor* A = ArenaActor.Get()) { A->GetDebugOptionsMutable().bShowPaths = bOn; } })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
		[
			BuildDebugCheckRow(
				TEXT("后退复核主轴"),
				[this]() { const ATcnDemoArenaActor* A = ArenaActor.Get(); return A && A->GetDebugOptions().bShowReviewAxis; },
				[this](bool bOn) { if (ATcnDemoArenaActor* A = ArenaActor.Get()) { A->GetDebugOptionsMutable().bShowReviewAxis = bOn; } })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
		[
			BuildDebugCheckRow(
				TEXT("32-unit 动态占位格"),
				[this]() { const ATcnDemoArenaActor* A = ArenaActor.Get(); return A && A->GetDebugOptions().bShowDynamicGrid; },
				[this](bool bOn) { if (ATcnDemoArenaActor* A = ArenaActor.Get()) { A->GetDebugOptionsMutable().bShowDynamicGrid = bOn; } })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 1.0f)
		[
			BuildDebugCheckRow(
				TEXT("优先级分离力矢量"),
				[this]() { const ATcnDemoArenaActor* A = ArenaActor.Get(); return A && A->GetDebugOptions().bShowSepVectors; },
				[this](bool bOn) { if (ATcnDemoArenaActor* A = ArenaActor.Get()) { A->GetDebugOptionsMutable().bShowSepVectors = bOn; } })
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("图例：橙环=站桩开战 · 青环=后退复核等待 · 绿环=已选中")))
			.Font(MakeFont(8, false))
			.ColorAndOpacity(FLinearColor(0.72f, 0.80f, 0.90f, 1.0f))
			.AutoWrapText(true)
		]
	);
}

FText STcnDemoHudWidget::GetModeBadgeText() const
{
	const ATcnDemoArenaActor* Arena = ArenaActor.Get();
	if (!Arena)
	{
		return FText::FromString(TEXT("未连接"));
	}
	switch (Arena->GetCombatRules().GetSimMode())
	{
	case ETcnDemoSimMode::Running:
		return FText::FromString(TEXT("仿真运行中"));
	case ETcnDemoSimMode::Paused:
		return FText::FromString(TEXT("已暂停"));
	case ETcnDemoSimMode::Finished:
		return FText::FromString(TEXT("战斗结束"));
	case ETcnDemoSimMode::Setup:
	default:
		return FText::FromString(TEXT("布阵准备"));
	}
}

FSlateColor STcnDemoHudWidget::GetModeBadgeColor() const
{
	const ATcnDemoArenaActor* Arena = ArenaActor.Get();
	if (!Arena)
	{
		return FLinearColor(0.30f, 0.34f, 0.40f, 1.0f);
	}
	switch (Arena->GetCombatRules().GetSimMode())
	{
	case ETcnDemoSimMode::Running:
		return FLinearColor(0.16f, 0.62f, 0.34f, 1.0f);
	case ETcnDemoSimMode::Paused:
		return FLinearColor(0.78f, 0.56f, 0.14f, 1.0f);
	case ETcnDemoSimMode::Finished:
		return FLinearColor(0.68f, 0.24f, 0.28f, 1.0f);
	case ETcnDemoSimMode::Setup:
	default:
		return FLinearColor(0.18f, 0.46f, 0.86f, 1.0f);
	}
}

FText STcnDemoHudWidget::GetAliveCountText() const
{
	const ATcnDemoArenaActor* Arena = ArenaActor.Get();
	if (!Arena)
	{
		return FText::GetEmpty();
	}
	int32 BlueAlive = 0;
	int32 RedAlive = 0;
	Arena->GetCombatRules().GetAliveCounts(BlueAlive, RedAlive);
	return FText::FromString(FString::Printf(TEXT("蓝方 %d  vs  红方 %d"), BlueAlive, RedAlive));
}

FText STcnDemoHudWidget::GetSimTimeText() const
{
	const ATcnDemoArenaActor* Arena = ArenaActor.Get();
	if (!Arena)
	{
		return FText::GetEmpty();
	}
	const FTcnDemoCombatRules& Rules = Arena->GetCombatRules();
	return FText::FromString(FString::Printf(TEXT("%.1fs | %d 帧 (%.2fx)"), Rules.GetSimTime(), Rules.GetFrameCount(), Arena->GetTimeScale()));
}

FText STcnDemoHudWidget::GetTopMetricsText() const
{
	const ATcnDemoArenaActor* Arena = ArenaActor.Get();
	if (!Arena)
	{
		return FText::GetEmpty();
	}
	const FTcnDemoCombatRules& Rules = Arena->GetCombatRules();
	const FTcnDemoMetrics& M = Rules.GetMetrics();
	const FTcnWorldDiagnostics D = Rules.GetNavDiagnostics();
	return FText::FromString(FString::Printf(
		TEXT("击退 %d(命中%d) | 跳背 %d | 筑墙 %d(推开%d) | 复核 %d | 逃脱换目标 %d | 局部A* %d | 宏A* %d | 重叠/幽灵/NaN: %d/%d/%d"),
		M.TankKnockbacks, M.KnockbackHits, M.MeleeLeaps, M.RangedWalls, M.WallPushes,
		D.RetreatReviewTriggers, D.EscapeRetargetTriggers, D.LocalAStarCalls, D.MacroAStarCalls,
		D.WallOverlapCount, D.GhostFootprintCount, D.NaNErrorCount));
}

FText STcnDemoHudWidget::GetSelectionSummaryText() const
{
	const ATcnDemoArenaActor* Arena = ArenaActor.Get();
	if (!Arena)
	{
		return FText::FromString(TEXT("未连接到战场 Actor"));
	}

	const FTcnDemoCombatRules& Rules = Arena->GetCombatRules();
	const TArray<int32> SelIds = Rules.GetSelectedUnitIds();
	if (SelIds.Num() == 0)
	{
		return FText::FromString(TEXT("未选中单位（左键点选 / 拖拽框选 / 双击选中同阵营同兵种）"));
	}

	if (SelIds.Num() == 1)
	{
		const FTcnDemoUnitState* Unit = Rules.FindUnitById(SelIds[0]);
		if (!Unit)
		{
			return FText::FromString(TEXT("未选中有效单位"));
		}
		FTcnUnitNavSnapshot Snap;
		const bool bHasSnap = Rules.GetUnitNavSnapshot(Unit->UnitId, Snap);
		FString StateTag = TEXT("常规");
		if (bHasSnap && Snap.bInForcedMotion) { StateTag = TEXT("强制位移中"); }
		else if (bHasSnap && Snap.bInRetreatReview) { StateTag = TEXT("后退复核等待"); }
		else if (Unit->bIsAttackingStationary) { StateTag = TEXT("站桩开战"); }
		else if (bHasSnap && Snap.bIsBypassing) { StateTag = TEXT("局部绕行"); }

		return FText::FromString(FString::Printf(
			TEXT("[#%d %s·%s] HP %.0f/%.0f | MP %.0f/%.0f | 技能 %d 次 | 攻 %.0f 速 %.2f 移 %.0f 程 %.0f | 状态: %s%s"),
			Unit->UnitId,
			*FTcnDemoScenarioFactory::GetTeamDisplayName(Unit->Team),
			*FTcnDemoScenarioFactory::GetArchetypeDisplayName(Unit->Archetype),
			Unit->Hp, Unit->MaxHp, Unit->Mana, Unit->MaxMana, Unit->SkillCastCount,
			Unit->Damage, Unit->AttackSpeed, Unit->MoveSpeed, Unit->AttackRange,
			*StateTag,
			Unit->LastEvent.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" | 最近: %s"), *Unit->LastEvent)));
	}

	int32 BlueCount = 0;
	int32 RedCount = 0;
	int32 TankCount = 0;
	int32 MeleeCount = 0;
	int32 RangedCount = 0;
	double HpRatioSum = 0.0;
	for (int32 Id : SelIds)
	{
		if (const FTcnDemoUnitState* U = Rules.FindUnitById(Id))
		{
			if (U->Team == ETcnDemoTeam::Blue) { ++BlueCount; } else { ++RedCount; }
			if (U->Archetype == ETcnDemoArchetype::Tank) { ++TankCount; }
			else if (U->Archetype == ETcnDemoArchetype::Melee) { ++MeleeCount; }
			else { ++RangedCount; }
			HpRatioSum += FMath::Clamp(U->Hp / FMath::Max(1.0, U->MaxHp), 0.0, 1.0);
		}
	}
	const double AvgHpPct = (SelIds.Num() > 0) ? (HpRatioSum / static_cast<double>(SelIds.Num()) * 100.0) : 0.0;
	return FText::FromString(FString::Printf(
		TEXT("已选中 %d 个单位（蓝 %d / 红 %d | 肉盾 %d · 近战 %d · 远程 %d | 平均血量 %.0f%%）"),
		SelIds.Num(), BlueCount, RedCount, TankCount, MeleeCount, RangedCount, AvgHpPct));
}

FText STcnDemoHudWidget::GetWinnerBannerText() const
{
	const ATcnDemoArenaActor* Arena = ArenaActor.Get();
	if (!Arena || !Arena->GetCombatRules().HasWinner())
	{
		return FText::GetEmpty();
	}
	const FTcnDemoCombatRules& Rules = Arena->GetCombatRules();
	const FTcnDemoMetrics& M = Rules.GetMetrics();
	FString Title = TEXT("平局！");
	if (!Rules.IsDraw())
	{
		Title = (Rules.GetWinnerTeam() == ETcnDemoTeam::Blue) ? TEXT("蓝方胜利！") : TEXT("红方胜利！");
	}
	return FText::FromString(FString::Printf(
		TEXT("%s\n用时 %.1fs | 蓝方总伤害 %.0f · 红方总伤害 %.0f"),
		*Title, Rules.GetSimTime(), M.BlueDamageDealt, M.RedDamageDealt));
}

EVisibility STcnDemoHudWidget::GetWinnerBannerVisibility() const
{
	const ATcnDemoArenaActor* Arena = ArenaActor.Get();
	return (Arena && Arena->GetCombatRules().HasWinner())
		? EVisibility::SelfHitTestInvisible
		: EVisibility::Collapsed;
}

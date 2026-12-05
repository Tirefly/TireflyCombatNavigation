// Copyright Tirefly. All Rights Reserved.

#include "Demo/TcnDemoScenarioFactory.h"
#include "Types/TcnConstants.h"

namespace
{
	constexpr double DemoWorldW = static_cast<double>(TcnConstants::DefaultGridWidth) * TcnConstants::DefaultCellSize;
	constexpr double DemoWorldH = static_cast<double>(TcnConstants::DefaultGridHeight) * TcnConstants::DefaultCellSize;

	FTcnDemoScenarioDef BuildDense32v32()
	{
		FTcnDemoScenarioDef Def;
		Def.Id = ETcnDemoScenarioId::Dense32v32;
		Def.DisplayName = TEXT("1. 密集方阵 32v32（后排混编近战·推荐）");
		Def.Description = TEXT("无墙高密度战场，红蓝各 32 人偏正方形紧密方阵（前排肉盾 + 中后排混编近战 + 远程），集中验证后退前复核与 [minWait, maxWait] 热调效果");

		const double CenterY = DemoWorldH * 0.5;
		auto AddPhalanx = [&Def, CenterY](ETcnDemoTeam Team, double Dir)
		{
			const double FrontX = DemoWorldW * 0.5 - Dir * 270.0;
			const double ColSpacing = 76.0;
			const double RowSpacing = 82.0;
			for (int32 Col = 0; Col < 4; ++Col)
			{
				for (int32 Row = 0; Row < 8; ++Row)
				{
					FTcnDemoUnitSpawnSpec Unit;
					Unit.Team = Team;
					Unit.LocalX = FrontX - Dir * static_cast<double>(Col) * ColSpacing;
					Unit.LocalY = CenterY + (static_cast<double>(Row) - 3.5) * RowSpacing;
					if (Col == 0)
					{
						Unit.Archetype = ETcnDemoArchetype::Tank;
					}
					else if (Col == 1)
					{
						Unit.Archetype = ETcnDemoArchetype::Melee;
					}
					else if (Col == 2)
					{
						Unit.Archetype = (Row == 0 || Row == 7 || Row == 3 || Row == 4)
							? ETcnDemoArchetype::Melee
							: ETcnDemoArchetype::Ranged;
					}
					else
					{
						Unit.Archetype = (Row == 1 || Row == 2 || Row == 5 || Row == 6)
							? ETcnDemoArchetype::Melee
							: ETcnDemoArchetype::Ranged;
					}
					Def.Units.Add(Unit);
				}
			}
		};

		AddPhalanx(ETcnDemoTeam::Blue, 1.0);
		AddPhalanx(ETcnDemoTeam::Red, -1.0);
		return Def;
	}

	FTcnDemoScenarioDef BuildStandard()
	{
		FTcnDemoScenarioDef Def;
		Def.Id = ETcnDemoScenarioId::Standard;
		Def.DisplayName = TEXT("2. 经典三排对冲（开局冲阵 + 残局验证）");
		Def.Description = TEXT("红蓝各 12 人经典三排对冲，验证冲阵阶段同向跟速零误绕、前排站桩后排绕行与残局零回走");
		Def.Obstacles.Add({ 37, 11, 42, 16, TEXT("北侧石柱") });
		Def.Obstacles.Add({ 37, 47, 42, 52, TEXT("南侧石柱") });

		const double CenterY = DemoWorldH * 0.5;
		auto AddSide = [&Def, CenterY](ETcnDemoTeam Team, double Dir)
		{
			const double CenterX = DemoWorldW * 0.5 - Dir * 480.0;
			for (int32 Idx = -1; Idx <= 1; ++Idx)
			{
				Def.Units.Add({ Team, ETcnDemoArchetype::Tank, CenterX + Dir * 88.0, CenterY + static_cast<double>(Idx) * 116.0 });
			}
			for (int32 Idx = -2; Idx <= 2; ++Idx)
			{
				Def.Units.Add({ Team, ETcnDemoArchetype::Melee, CenterX - Dir * 16.0, CenterY + static_cast<double>(Idx) * 86.0 });
			}
			for (int32 Idx = 0; Idx < 4; ++Idx)
			{
				Def.Units.Add({ Team, ETcnDemoArchetype::Ranged, CenterX - Dir * 136.0, CenterY + (static_cast<double>(Idx) - 1.5) * 96.0 });
			}
		};

		AddSide(ETcnDemoTeam::Blue, 1.0);
		AddSide(ETcnDemoTeam::Red, -1.0);
		return Def;
	}

	FTcnDemoScenarioDef BuildSymmetricBypass()
	{
		FTcnDemoScenarioDef Def;
		Def.Id = ETcnDemoScenarioId::SymmetricBypass;
		Def.DisplayName = TEXT("3. 对称堵路防抽搐测试");
		Def.Description = TEXT("1 名肉盾正中顶住敌人，1 名后排近战从正中线逼近，验证 bypassSide 34 帧承诺单侧果断绕过、无左右抽搐");

		const double CenterX = DemoWorldW * 0.5;
		const double CenterY = DemoWorldH * 0.5;
		Def.Units.Add({ ETcnDemoTeam::Blue, ETcnDemoArchetype::Tank, CenterX - 120.0, CenterY });
		Def.Units.Add({ ETcnDemoTeam::Blue, ETcnDemoArchetype::Melee, CenterX - 260.0, CenterY });
		Def.Units.Add({ ETcnDemoTeam::Red, ETcnDemoArchetype::Tank, CenterX + 120.0, CenterY });
		Def.Units.Add({ ETcnDemoTeam::Red, ETcnDemoArchetype::Melee, CenterX + 260.0, CenterY });
		return Def;
	}

	FTcnDemoScenarioDef BuildDeadlockEscape()
	{
		FTcnDemoScenarioDef Def;
		Def.Id = ETcnDemoScenarioId::DeadlockEscape;
		Def.DisplayName = TEXT("4. 死堵逃脱换敌测试");
		Def.Description = TEXT("蓝方近战被半包围友军肉盾堵在口袋里，侧翼存在另一可达红方目标；验证 maxWait 超时后独立 escapeRetargetAt 脱困切敌");
		Def.Obstacles.Add({ 38, 22, 41, 27, TEXT("北侧封口石") });
		Def.Obstacles.Add({ 38, 36, 41, 41, TEXT("南侧封口石") });

		const double CenterX = DemoWorldW * 0.5;
		const double CenterY = DemoWorldH * 0.5;
		Def.Units.Add({ ETcnDemoTeam::Blue, ETcnDemoArchetype::Tank, CenterX - 130.0, CenterY - 82.0 });
		Def.Units.Add({ ETcnDemoTeam::Blue, ETcnDemoArchetype::Tank, CenterX - 130.0, CenterY });
		Def.Units.Add({ ETcnDemoTeam::Blue, ETcnDemoArchetype::Tank, CenterX - 130.0, CenterY + 82.0 });
		Def.Units.Add({ ETcnDemoTeam::Blue, ETcnDemoArchetype::Melee, CenterX - 225.0, CenterY });
		Def.Units.Add({ ETcnDemoTeam::Red, ETcnDemoArchetype::Tank, CenterX + 80.0, CenterY - 82.0 });
		Def.Units.Add({ ETcnDemoTeam::Red, ETcnDemoArchetype::Tank, CenterX + 80.0, CenterY });
		Def.Units.Add({ ETcnDemoTeam::Red, ETcnDemoArchetype::Tank, CenterX + 80.0, CenterY + 82.0 });
		Def.Units.Add({ ETcnDemoTeam::Red, ETcnDemoArchetype::Ranged, CenterX - 220.0, CenterY - 420.0 });
		return Def;
	}

	FTcnDemoScenarioDef BuildCorridor()
	{
		FTcnDemoScenarioDef Def;
		Def.Id = ETcnDemoScenarioId::Corridor;
		Def.DisplayName = TEXT("5. 狭口前排卡位与 31 钻缝");
		Def.Description = TEXT("中路高墙形成窄口，前排肉盾卡住山口开战，验证后排近战 31 vs 32 钻缝、外圈兜底与复核窗口协同");
		Def.Obstacles.Add({ 38, 6, 41, 24, TEXT("北侧高墙") });
		Def.Obstacles.Add({ 38, 39, 41, 57, TEXT("南侧高墙") });

		const double CenterY = DemoWorldH * 0.5;
		auto AddSide = [&Def, CenterY](ETcnDemoTeam Team, double Dir)
		{
			const double CenterX = DemoWorldW * 0.5 - Dir * 390.0;
			for (int32 Idx = -1; Idx <= 1; ++Idx)
			{
				Def.Units.Add({ Team, ETcnDemoArchetype::Tank, CenterX + Dir * 70.0, CenterY + static_cast<double>(Idx) * 98.0 });
			}
			for (int32 Idx = -2; Idx <= 2; ++Idx)
			{
				Def.Units.Add({ Team, ETcnDemoArchetype::Melee, CenterX - Dir * 32.0, CenterY + static_cast<double>(Idx) * 74.0 });
			}
			for (int32 Idx = -1; Idx <= 1; ++Idx)
			{
				Def.Units.Add({ Team, ETcnDemoArchetype::Ranged, CenterX - Dir * 138.0, CenterY + static_cast<double>(Idx) * 96.0 });
			}
		};

		AddSide(ETcnDemoTeam::Blue, 1.0);
		AddSide(ETcnDemoTeam::Red, -1.0);
		return Def;
	}

	FTcnDemoScenarioDef BuildWedge()
	{
		FTcnDemoScenarioDef Def;
		Def.Id = ETcnDemoScenarioId::Wedge;
		Def.DisplayName = TEXT("6. 双排纵深包抄（无墙）");
		Def.Description = TEXT("重甲肉盾顶住正面，纵深近战大队从正后方切入，观察侧翼包抄、分离力侧滑与残局直扑远程");

		const double CenterY = DemoWorldH * 0.5;
		auto AddSide = [&Def, CenterY](ETcnDemoTeam Team, double Dir)
		{
			const double CenterX = DemoWorldW * 0.5 - Dir * 440.0;
			Def.Units.Add({ Team, ETcnDemoArchetype::Tank, CenterX + Dir * 96.0, CenterY - 64.0 });
			Def.Units.Add({ Team, ETcnDemoArchetype::Tank, CenterX + Dir * 96.0, CenterY + 64.0 });
			for (int32 Col = 0; Col < 2; ++Col)
			{
				for (int32 Row = -1; Row <= 1; ++Row)
				{
					Def.Units.Add({
						Team,
						ETcnDemoArchetype::Melee,
						CenterX - Dir * (10.0 + static_cast<double>(Col) * 82.0),
						CenterY + static_cast<double>(Row) * 72.0
					});
				}
			}
			for (int32 Idx = -1; Idx <= 1; ++Idx)
			{
				Def.Units.Add({ Team, ETcnDemoArchetype::Ranged, CenterX - Dir * 192.0, CenterY + static_cast<double>(Idx) * 104.0 });
			}
		};

		AddSide(ETcnDemoTeam::Blue, 1.0);
		AddSide(ETcnDemoTeam::Red, -1.0);
		return Def;
	}
}

FTcnDemoScenarioDef FTcnDemoScenarioFactory::BuildScenario(ETcnDemoScenarioId ScenarioId)
{
	switch (ScenarioId)
	{
	case ETcnDemoScenarioId::Standard:
		return BuildStandard();
	case ETcnDemoScenarioId::SymmetricBypass:
		return BuildSymmetricBypass();
	case ETcnDemoScenarioId::DeadlockEscape:
		return BuildDeadlockEscape();
	case ETcnDemoScenarioId::Corridor:
		return BuildCorridor();
	case ETcnDemoScenarioId::Wedge:
		return BuildWedge();
	case ETcnDemoScenarioId::Dense32v32:
	default:
		return BuildDense32v32();
	}
}

TArray<ETcnDemoScenarioId> FTcnDemoScenarioFactory::GetAllScenarioIds()
{
	return {
		ETcnDemoScenarioId::Dense32v32,
		ETcnDemoScenarioId::Standard,
		ETcnDemoScenarioId::SymmetricBypass,
		ETcnDemoScenarioId::DeadlockEscape,
		ETcnDemoScenarioId::Corridor,
		ETcnDemoScenarioId::Wedge
	};
}

FString FTcnDemoScenarioFactory::GetScenarioDisplayName(ETcnDemoScenarioId ScenarioId)
{
	return BuildScenario(ScenarioId).DisplayName;
}

FString FTcnDemoScenarioFactory::GetScenarioDescription(ETcnDemoScenarioId ScenarioId)
{
	return BuildScenario(ScenarioId).Description;
}

FString FTcnDemoScenarioFactory::GetArchetypeDisplayName(ETcnDemoArchetype Archetype)
{
	switch (Archetype)
	{
	case ETcnDemoArchetype::Tank:
		return TEXT("前排肉盾");
	case ETcnDemoArchetype::Ranged:
		return TEXT("远程输出");
	case ETcnDemoArchetype::Melee:
	default:
		return TEXT("近战输出");
	}
}

FString FTcnDemoScenarioFactory::GetTeamDisplayName(ETcnDemoTeam Team)
{
	return (Team == ETcnDemoTeam::Blue) ? TEXT("蓝方") : TEXT("红方");
}

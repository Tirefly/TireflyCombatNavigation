// Copyright Tirefly. All Rights Reserved.

#include "Tests/TcnBenchmarkScenarios.h"
#include "Types/TcnConstants.h"

static constexpr double TcnBenchWorldW = static_cast<double>(TcnConstants::DefaultGridWidth) * TcnConstants::DefaultCellSize;
static constexpr double TcnBenchWorldH = static_cast<double>(TcnConstants::DefaultGridHeight) * TcnConstants::DefaultCellSize;

FTcnBenchmarkScenarioDef FTcnBenchmarkScenarios::BuildDense32v32()
{
	FTcnBenchmarkScenarioDef Def;
	Def.Id = TEXT("dense32v32");

	const double Cy = TcnBenchWorldH * 0.5;
	auto AddPhalanx = [&Def, Cy](int32 Team, double Dir)
	{
		const double FrontX = TcnBenchWorldW * 0.5 - Dir * 270.0;
		const double ColSpacing = 76.0;
		const double RowSpacing = 82.0;
		for (int32 Col = 0; Col < 4; ++Col)
		{
			for (int32 Row = 0; Row < 8; ++Row)
			{
				const double X = FrontX - Dir * static_cast<double>(Col) * ColSpacing;
				const double Y = Cy + (static_cast<double>(Row) - 3.5) * RowSpacing;
				ETcnBenchmarkArchetype Arch = ETcnBenchmarkArchetype::Melee;
				if (Col == 0)
				{
					Arch = ETcnBenchmarkArchetype::Tank;
				}
				else if (Col == 1)
				{
					Arch = ETcnBenchmarkArchetype::Melee;
				}
				else if (Col == 2)
				{
					Arch = (Row == 0 || Row == 7 || Row == 3 || Row == 4)
						? ETcnBenchmarkArchetype::Melee
						: ETcnBenchmarkArchetype::Ranged;
				}
				else
				{
					Arch = (Row == 1 || Row == 2 || Row == 5 || Row == 6)
						? ETcnBenchmarkArchetype::Melee
						: ETcnBenchmarkArchetype::Ranged;
				}
				Def.Units.Add(FTcnBenchmarkUnitSpawn{ Team, Arch, X, Y, Col >= 1 });
			}
		}
	};

	AddPhalanx(0, 1.0);
	AddPhalanx(1, -1.0);
	return Def;
}

FTcnBenchmarkScenarioDef FTcnBenchmarkScenarios::BuildStandard()
{
	FTcnBenchmarkScenarioDef Def;
	Def.Id = TEXT("standard");
	Def.Obstacles.Add(FTcnBenchmarkObstacleRect{ 37, 11, 42, 16 });
	Def.Obstacles.Add(FTcnBenchmarkObstacleRect{ 37, 47, 42, 52 });

	const double Cy = TcnBenchWorldH * 0.5;
	auto AddSide = [&Def, Cy](int32 Team, double Dir)
	{
		const double Cx = TcnBenchWorldW * 0.5 - Dir * 480.0;
		for (int32 I = -1; I <= 1; ++I)
		{
			Def.Units.Add(FTcnBenchmarkUnitSpawn{ Team, ETcnBenchmarkArchetype::Tank, Cx + Dir * 88.0, Cy + static_cast<double>(I) * 116.0, false });
		}
		for (int32 I = -2; I <= 2; ++I)
		{
			Def.Units.Add(FTcnBenchmarkUnitSpawn{ Team, ETcnBenchmarkArchetype::Melee, Cx - Dir * 16.0, Cy + static_cast<double>(I) * 86.0, true });
		}
		for (int32 I = 0; I < 4; ++I)
		{
			Def.Units.Add(FTcnBenchmarkUnitSpawn{ Team, ETcnBenchmarkArchetype::Ranged, Cx - Dir * 136.0, Cy + (static_cast<double>(I) - 1.5) * 96.0, true });
		}
	};

	AddSide(0, 1.0);
	AddSide(1, -1.0);
	return Def;
}

FTcnBenchmarkScenarioDef FTcnBenchmarkScenarios::BuildSymmetricBypass()
{
	FTcnBenchmarkScenarioDef Def;
	Def.Id = TEXT("symmetricBypass");

	const double Cx = TcnBenchWorldW * 0.5;
	const double Cy = TcnBenchWorldH * 0.5;
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 0, ETcnBenchmarkArchetype::Tank, Cx - 120.0, Cy, false });
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 0, ETcnBenchmarkArchetype::Melee, Cx - 260.0, Cy, true });
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 1, ETcnBenchmarkArchetype::Tank, Cx + 120.0, Cy, false });
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 1, ETcnBenchmarkArchetype::Melee, Cx + 260.0, Cy, true });
	return Def;
}

FTcnBenchmarkScenarioDef FTcnBenchmarkScenarios::BuildDeadlockEscape()
{
	FTcnBenchmarkScenarioDef Def;
	Def.Id = TEXT("deadlockEscape");
	Def.Obstacles.Add(FTcnBenchmarkObstacleRect{ 38, 22, 41, 27 });
	Def.Obstacles.Add(FTcnBenchmarkObstacleRect{ 38, 36, 41, 41 });

	const double Cx = TcnBenchWorldW * 0.5;
	const double Cy = TcnBenchWorldH * 0.5;
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 0, ETcnBenchmarkArchetype::Tank, Cx - 130.0, Cy - 82.0, false });
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 0, ETcnBenchmarkArchetype::Tank, Cx - 130.0, Cy, false });
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 0, ETcnBenchmarkArchetype::Tank, Cx - 130.0, Cy + 82.0, false });
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 0, ETcnBenchmarkArchetype::Melee, Cx - 225.0, Cy, true });

	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 1, ETcnBenchmarkArchetype::Tank, Cx + 80.0, Cy - 82.0, false });
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 1, ETcnBenchmarkArchetype::Tank, Cx + 80.0, Cy, false });
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 1, ETcnBenchmarkArchetype::Tank, Cx + 80.0, Cy + 82.0, false });
	Def.Units.Add(FTcnBenchmarkUnitSpawn{ 1, ETcnBenchmarkArchetype::Ranged, Cx - 220.0, Cy - 420.0, false });
	return Def;
}

FTcnBenchmarkScenarioDef FTcnBenchmarkScenarios::BuildCorridor()
{
	FTcnBenchmarkScenarioDef Def;
	Def.Id = TEXT("corridor");
	Def.Obstacles.Add(FTcnBenchmarkObstacleRect{ 38, 6, 41, 24 });
	Def.Obstacles.Add(FTcnBenchmarkObstacleRect{ 38, 39, 41, 57 });

	const double Cy = TcnBenchWorldH * 0.5;
	auto AddSide = [&Def, Cy](int32 Team, double Dir)
	{
		const double Cx = TcnBenchWorldW * 0.5 - Dir * 390.0;
		for (int32 I = -1; I <= 1; ++I)
		{
			Def.Units.Add(FTcnBenchmarkUnitSpawn{ Team, ETcnBenchmarkArchetype::Tank, Cx + Dir * 70.0, Cy + static_cast<double>(I) * 98.0, false });
		}
		for (int32 I = -2; I <= 2; ++I)
		{
			Def.Units.Add(FTcnBenchmarkUnitSpawn{ Team, ETcnBenchmarkArchetype::Melee, Cx - Dir * 32.0, Cy + static_cast<double>(I) * 74.0, true });
		}
		for (int32 I = -1; I <= 1; ++I)
		{
			Def.Units.Add(FTcnBenchmarkUnitSpawn{ Team, ETcnBenchmarkArchetype::Ranged, Cx - Dir * 138.0, Cy + static_cast<double>(I) * 96.0, true });
		}
	};

	AddSide(0, 1.0);
	AddSide(1, -1.0);
	return Def;
}

FTcnBenchmarkScenarioDef FTcnBenchmarkScenarios::BuildWedge()
{
	FTcnBenchmarkScenarioDef Def;
	Def.Id = TEXT("wedge");

	const double Cy = TcnBenchWorldH * 0.5;
	auto AddSide = [&Def, Cy](int32 Team, double Dir)
	{
		const double Cx = TcnBenchWorldW * 0.5 - Dir * 440.0;
		Def.Units.Add(FTcnBenchmarkUnitSpawn{ Team, ETcnBenchmarkArchetype::Tank, Cx + Dir * 96.0, Cy - 64.0, false });
		Def.Units.Add(FTcnBenchmarkUnitSpawn{ Team, ETcnBenchmarkArchetype::Tank, Cx + Dir * 96.0, Cy + 64.0, false });
		for (int32 Col = 0; Col < 2; ++Col)
		{
			for (int32 Row = -1; Row <= 1; ++Row)
			{
				Def.Units.Add(FTcnBenchmarkUnitSpawn{
					Team,
					ETcnBenchmarkArchetype::Melee,
					Cx - Dir * (10.0 + static_cast<double>(Col) * 82.0),
					Cy + static_cast<double>(Row) * 72.0,
					true
				});
			}
		}
		for (int32 I = -1; I <= 1; ++I)
		{
			Def.Units.Add(FTcnBenchmarkUnitSpawn{ Team, ETcnBenchmarkArchetype::Ranged, Cx - Dir * 192.0, Cy + static_cast<double>(I) * 104.0, true });
		}
	};

	AddSide(0, 1.0);
	AddSide(1, -1.0);
	return Def;
}

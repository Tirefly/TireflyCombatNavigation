// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace TcnConstants
{
	// 细栅格与固定逻辑帧率常量
	inline constexpr double DefaultCellSize = 32.0;

	// 局部坐标旋转往返可能落到格线的前一个浮点值，只在求索引时消除舍入误差。
	FORCEINLINE int32 FloorGridCoordinate(double Coordinate)
	{
		const double Boundary = FMath::RoundToDouble(Coordinate);
		return FMath::FloorToInt(FMath::Abs(Coordinate - Boundary) <= 1.e-9 ? Boundary : Coordinate);
	}

	/**
	 * @param Index 从零开始的格号
	 * @param CellSize 导航格长或聚合格长
	 * @param Length 物理边长
	 * @return 考虑末格被外框截断后的实际中心。
	 */
	FORCEINLINE double GridCenter(int32 Index, double CellSize, double Length)
	{
		const double Start = Index * CellSize;
		return Start + FMath::Min(CellSize, Length - Start) * 0.5;
	}

	inline constexpr int32 DefaultGridWidth = 80;
	inline constexpr int32 DefaultGridHeight = 64;
	inline constexpr int32 LogicHz = 30;
	inline constexpr double LogicDt = 1.0 / static_cast<double>(LogicHz);
	inline constexpr uint32 DefaultRngSeed = 20261203u;

	// 局部/宏观 8 向定点 A* 代价常量（int32 定点，避免浮点进入堆排序）
	inline constexpr int32 CostOrthogonal = 15;
	inline constexpr int32 CostDiagonal = 21;
	inline constexpr int32 BypassSidePenalty = 5;
	inline constexpr int32 BypassSideTieBias = 2;

	// WC3 1.27a 核心全局标量常量
	inline constexpr double CloseRetryDist = 144.0;
	inline constexpr double RetryStepAux = 10.0;
	inline constexpr double FormationDistBase = 256.0;
	inline constexpr double HalfCellCollision = 16.0;
	inline constexpr double YieldStepBase = 4.0;
	inline constexpr double DotDecelThreshold = 0.95;
	inline constexpr double SpeedDecayFactor = 0.33;
	inline constexpr double LocalSepWeight = 5.5;
	inline constexpr double RadiusSpacingMult = 2.0;
	inline constexpr double LocalRepathMult = 2.5;
	inline constexpr double UnitNorm = 1.0;
	inline constexpr double EpsilonDeadzone = 0.001;
	inline constexpr double ArriveAngleTol = 0.2;
	inline constexpr double ZeroAngleEps = 2e-7;
	inline constexpr double MeleeRangeMax = 128.0;
	inline constexpr int32 LocalAStarBudget = 96;
	inline constexpr int32 YieldOtherFrames = 20;
	inline constexpr int32 YieldSelfFrames = 4;

	// 规格书勘误对齐（以 JS 实测全绿值为准）与状态机阈值
	inline constexpr double KnockbackRayStep = 16.0;
	inline constexpr double WallObbPadLengthCells = 0.25;
	inline constexpr double WallObbPadThicknessCells = 0.32;
	inline constexpr double WallPushDuration = 0.14;
	inline constexpr double WallCenterlineEps = 1e-2;
	inline constexpr double CorridorForbidRetreatCells = -0.5;
	inline constexpr double ReviewNetProgressCells = 0.9;
	inline constexpr int32 RecentCellCapacity = 8;

	/** 4 档离散碰撞 Footprint 规格 */
	struct FTcnTierFootprintSpec
	{
		int32 Tier;
		int32 HalfCells;
		int32 NearOffset;
		int32 NearSpan;
	};

	inline constexpr FTcnTierFootprintSpec TierFootprints[4] =
	{
		{ 0, 0, 1, 3 },
		{ 1, 0, 2, 4 },
		{ 2, 1, 2, 5 },
		{ 3, 1, 3, 6 },
	};

	/** 连续碰撞半径映射至 4 档离散碰撞分档（0..3） */
	FORCEINLINE int32 GetCollisionTier(double CollisionRadius, double CellSize = DefaultCellSize)
	{
		const double Cells = (CellSize > 0.0) ? (CollisionRadius / CellSize) : 0.0;
		if (Cells < 0.5)
		{
			return 0;
		}
		if (Cells < 1.0)
		{
			return 1;
		}
		if (Cells < 1.5)
		{
			return 2;
		}
		return 3;
	}

	/** TurnTable 16 档转向插值参数 */
	struct FTcnTurnTableEntry
	{
		double Accel;
		double MaxRate;
		double DampThresh;
		double DampExp;
	};

	inline constexpr FTcnTurnTableEntry TurnTable[16] =
	{
		{ 0.07,  0.20, 0.20, 0.25 },
		{ 0.03,  0.10, 0.20, 0.25 },
		{ 0.015, 0.40, 0.80, 0.25 },
		{ 0.005, 0.10, 1.20, 0.50 },
		{ 0.04,  0.15, 1.20, 0.60 },
		{ 0.05,  0.18, 1.20, 0.60 },
		{ 0.10,  0.30, 0.80, 0.40 },
		{ 0.003, 0.08, 1.20, 0.50 },
		{ 0.001, 0.05, 1.40, 0.50 },
		{ 0.07,  0.20, 0.20, 0.25 },
		{ 0.07,  0.20, 0.20, 0.25 },
		{ 0.07,  0.20, 0.20, 0.25 },
		{ 0.07,  0.20, 0.20, 0.25 },
		{ 0.07,  0.20, 0.20, 0.25 },
		{ 0.07,  0.20, 0.20, 0.25 },
		{ 0.07,  0.20, 0.20, 0.25 },
	};

	/** SepTable 5 档二次衰减分离力参数 */
	struct FTcnSepTableEntry
	{
		double K;
		double Deadzone;
		double P2;
		double P3;
		double P4;
	};

	inline constexpr FTcnSepTableEntry SepTable[5] =
	{
		{ 5.0,  0.01, 0.5, 0.4, 0.4 },
		{ 7.0,  0.01, 0.2, 0.4, 0.7 },
		{ 8.0,  0.01, 0.2, 0.4, 0.7 },
		{ 9.0,  0.01, 0.2, 0.4, 0.7 },
		{ 10.0, 0.01, 0.2, 0.4, 0.7 },
	};
}

namespace TcnNavFlags
{
	inline constexpr uint32 None = 0u;
	inline constexpr uint32 Arrived = 0x10000u;
	inline constexpr uint32 Blocked = 0x20000u;
	inline constexpr uint32 Partial = 0x80000u;
}

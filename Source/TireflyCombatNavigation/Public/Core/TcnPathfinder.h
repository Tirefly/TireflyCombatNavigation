// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/TcnPathMap.h"
#include "Core/TcnUnitRecord.h"
#include "Types/TcnNavTypes.h"

#pragma region LocalPathQuery

/** 局部 8 向定点动态 A* 查询参数 */
struct FTcnLocalPathQuery
{
	double UnitX = 0.0;
	double UnitY = 0.0;
	double CollisionRadius = 32.0;
	int32 SelfFootprintId = INDEX_NONE;
	int32 TargetFootprintId = INDEX_NONE;
	double GoalX = 0.0;
	double GoalY = 0.0;
	int32 Budget = TcnConstants::LocalAStarBudget;
	int32 BypassSide = 0;
	FTcnNavTuningParams Tuning;
	bool bHasForwardVec = false;
	double ForwardX = 1.0;
	double ForwardY = 0.0;
	bool bForbidRetreat = false;
	const int32* RecentCells = nullptr;
	int32 RecentCellCount = 0;
	// 仅在已有路点被真实扫掠持续拒绝后启用。常规搜索仍按原有格心判定。
	bool bCheckFullFootprint = false;
};

/** 局部 8 向定点动态 A* 查询结果 */
struct FTcnLocalPathResult
{
	TArray<FTcnWaypoint2D> Waypoints;
	bool bPartial = false;
	int32 Expanded = 0;
	bool bReached = false;
	int32 TotalCost = 0;
};

#pragma endregion

#pragma region Pathfinder

/**
 * 双层确定性寻路器（对应 pathfinder.js）
 * - 宏观层：基于 3 层静态金字塔 Layer 0 的 int32 定点 8 向 A* 与共线简化
 * - 局部层：基于细栅格的 int32 定点 8 向动态 A*（3-bit 防切角、1 格静态墙缓冲、bypassSide、forbidRetreat 走廊禁退）
 */
class TIREFLYCOMBATNAVIGATION_API FTcnPathfinder
{
public:
	FTcnPathfinder() = default;

	/** 绑定路径图并预分配所有搜索缓冲区 */
	void Initialize(FTcnPathMap* InPathMap);

	/** 每帧重置局部 A* 总预算 */
	void ResetFrameBudget();

	/** 检查当前帧是否仍有剩余局部 A* 预算 */
	bool HasLocalBudget() const;

	int32 GetFrameLocalBudgetUsed() const { return FrameLocalBudgetUsed; }
	int32 GetFrameLocalBudgetCap() const { return FrameLocalBudgetCap; }
	void SetFrameLocalBudgetCap(int32 InCap) { FrameLocalBudgetCap = FMath::Max(1, InCap); }

	/** 宏观静态金字塔寻路（完全忽略动态单位） */
	void FindMacroPath(double StartWx, double StartWy, double GoalWx, double GoalWy, TArray<FTcnWaypoint2D>& OutWaypoints);

	/** 局部 8 向定点动态 A* */
	FTcnLocalPathResult FindLocalPath(const FTcnLocalPathQuery& Query);

private:
	struct FHeapNode
	{
		int32 Idx = 0;
		int32 F = 0;
	};

	void HeapClear(TArray<FHeapNode>& Heap);
	void HeapPush(TArray<FHeapNode>& Heap, const FHeapNode& Node);
	FHeapNode HeapPop(TArray<FHeapNode>& Heap);
	void SimplifyMacroWaypoints(TArray<FTcnWaypoint2D>& InOutPoints) const;

	FTcnPathMap* PathMap = nullptr;
	int32 FrameLocalBudgetUsed = 0;
	int32 FrameLocalBudgetCap = 2400;

	// 局部 A* 预分配缓冲
	TArray<int32> GScore;
	TArray<int32> Parent;
	TArray<int32> ClosedStamp;
	TArray<int32> OpenStamp;
	int32 SearchStamp = 1;
	TArray<FHeapNode> LocalHeap;

	// 宏观 A* 预分配缓冲
	TArray<int32> MacroGScore;
	TArray<int32> MacroParent;
	TArray<uint8> MacroClosed;
	TArray<FHeapNode> MacroHeap;
};

#pragma endregion

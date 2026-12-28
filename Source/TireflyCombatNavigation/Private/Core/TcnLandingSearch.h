// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/TcnLandingTypes.h"



// 一次只读落点计算使用的局部几何。所有障碍都已经扩张了申请半径，查点不触碰导航状态。
class FTcnLandingSearch
{
public:
	// 传入实际外框长宽和未注册单位半径。
	FTcnLandingSearch(FVector2D Bounds, double InRadius);

	/**
	 * @param Low 轴对齐矩形最小角，圆形障碍时为圆心
	 * @param High 轴对齐矩形最大角，圆形障碍时为圆心
	 * @param AddedRadius 已有碰撞体半径，格子传零
	 * @param Reason 与该区域重叠时的拒绝原因
	 */
	void Block(FVector2D Low, FVector2D High, double AddedRadius, ETcnLandingReason Reason);

	// 返回整圆在原位置的判定结果。
	ETcnLandingReason Check(FVector2D Center) const;

	// 返回是否找到允许范围内离期望点最近的圆心。
	bool Find(const FTcnLandingQuery& Query, FVector2D& OutCenter) const;

private:
	// 由外框和阻挡边界组成的线段。
	struct FEdge
	{
		FVector2D Start;
		FVector2D End;
	};

	// 障碍的外扩圆弧，使用完整圆计算交点，再过滤位于阻挡内部的候选。
	struct FCircle
	{
		FVector2D Center;
		double Radius;
	};

	// 扩张后的圆角矩形，Low 与 High 相等时为圆。
	struct FBlock
	{
		FVector2D Low;
		FVector2D High;
		double Padding;
		ETcnLandingReason Reason;
	};

	// 可行圆心的边界。
	FVector2D Limit;
	// 本次申请半径。
	double Radius;
	// 仅包含与搜索范围相交的阻挡。
	TArray<FBlock> Blocks;
};

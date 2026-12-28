// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 水平刚体变换。内核 XY 始终在局部空间，地形缓存和强制位移的 Z 始终为世界高度。 */
struct FTcnBoardTransform
{
	FTcnBoardTransform() = default;

	FTcnBoardTransform(
		const FVector& InOrigin,
		double InYawDegrees)
		: Origin(InOrigin)
		, YawRadians(FMath::DegreesToRadians(FRotator::NormalizeAxis(InYawDegrees)))
	{
		FMath::SinCos(&SinYaw, &CosYaw, YawRadians);
	}

	// 返回世界向量，避免给速度或墙法线叠加平移。
	FVector2D ToWorldVector(FVector2D Local) const
	{
		return FVector2D(CosYaw * Local.X - SinYaw * Local.Y, SinYaw * Local.X + CosYaw * Local.Y);
	}

	// 返回局部向量，旋转矩阵的逆等于转置。
	FVector2D ToLocalVector(FVector2D World) const
	{
		return FVector2D(CosYaw * World.X + SinYaw * World.Y, CosYaw * World.Y - SinYaw * World.X);
	}

	// 返回相对于网格最小角的局部位置。
	FVector2D ToLocalXY(FVector2D World) const
	{
		return ToLocalVector(World - FVector2D(Origin));
	}

	// 返回世界平面位置。
	FVector2D ToWorldXY(FVector2D Local) const
	{
		return ToWorldVector(Local) + FVector2D(Origin);
	}

	// 返回含绝对高度的世界坐标，防止重复加地面高度。
	FVector AtHeight(FVector2D Local, double WorldZ) const
	{
		return FVector(ToWorldXY(Local), WorldZ);
	}

	// 局部零点在世界中的位置。
	FVector Origin = FVector::ZeroVector;

	// 初始朝向和位姿回读共用的弧度偏角。
	double YawRadians = 0.0;

private:
	// 仅在创建世界时计算一次。
	double SinYaw = 0.0;
	double CosYaw = 1.0;
};

// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "StaticProvider/TcnStaticNavProvider.h"
#include "Types/TcnNavTypes.h"

#pragma region GridNavProvider

/**
 * 纯栅格静态导航提供者（Phase 1 默认实现，不依赖 RecastNavMesh / DetourCrowd）
 * 支持单层 2.5D 平地、轴对齐矩形静态障碍与单格静态障碍配置。
 */
class TIREFLYCOMBATNAVIGATION_API FTcnGridNavProvider final : public ITcnStaticNavProvider
{
public:
	FTcnGridNavProvider(
		int32 InGridWidth = TcnConstants::DefaultGridWidth,
		int32 InGridHeight = TcnConstants::DefaultGridHeight,
		double InCellSize = TcnConstants::DefaultCellSize,
		double InBoardOriginZ = 0.0);

	/** 重置地图尺寸与静态阻挡数据 */
	void Reset(int32 InGridWidth, int32 InGridHeight, double InCellSize, double InBoardOriginZ = 0.0);

	/** 清空所有静态障碍 */
	void ClearStaticObstacles();

	/** 添加轴对齐矩形静态障碍（世界坐标） */
	void AddStaticRect(const FTcnRect2D& WorldRect);

	/** 设置单个细栅格的静态阻挡状态 */
	void SetStaticBlockedCell(int32 CellX, int32 CellY, bool bBlocked);

	//~ Begin ITcnStaticNavProvider Interface
	// 返回显式选用的平面来源。
	virtual ETcnGroundSource GetGroundSource() const override { return ETcnGroundSource::GS_Plane; }
	virtual double GetCellSize() const override;
	virtual int32 GetGridWidth() const override;
	virtual int32 GetGridHeight() const override;
	virtual double GetBoardOriginZ() const override;
	virtual bool IsStaticBlockedCell(int32 CellX, int32 CellY) const override;
	virtual void FillInitialStaticBlockedMask(TArray<uint8>& OutBlockedMask) const override;
	virtual double SampleSurfaceHeightZ(double WorldX, double WorldY) const override;
	//~ End ITcnStaticNavProvider Interface

private:
	int32 GridWidth = TcnConstants::DefaultGridWidth;
	int32 GridHeight = TcnConstants::DefaultGridHeight;
	double CellSize = TcnConstants::DefaultCellSize;
	double BoardOriginZ = 0.0;
	TArray<uint8> StaticBlockedMask;
};

#pragma endregion

// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/TcnSpatialTypes.h"

#pragma region StaticNavProviderInterface

/**
 * 静态导航层抽象接口（单层 2.5D）
 * Phase 1 由 FTcnGridNavProvider 提供纯栅格实现，Phase 2 扩展 FTcnRecastNavProvider。
 */
class ITcnStaticNavProvider
{
public:
	virtual ~ITcnStaticNavProvider() = default;

	// 返回当前高度的真实来源，未声明来源的自定义提供者不能冒充已烘焙网格。
	virtual ETcnGroundSource GetGroundSource() const { return ETcnGroundSource::GS_Invalid; }

	/** 返回细栅格单元尺寸（世界单位） */
	virtual double GetCellSize() const = 0;

	/** 返回细栅格列数（X 方向） */
	virtual int32 GetGridWidth() const = 0;

	/** 返回细栅格行数（Y 方向） */
	virtual int32 GetGridHeight() const = 0;

	/** 返回 2.5D 基准高度 Z */
	virtual double GetBoardOriginZ() const = 0;

	/** 查询指定细栅格是否被静态地形阻挡 */
	virtual bool IsStaticBlockedCell(int32 CellX, int32 CellY) const = 0;

	/** 批量填充初始静态阻挡掩码（长度 = GridWidth * GridHeight，1=阻挡，0=通行） */
	virtual void FillInitialStaticBlockedMask(TArray<uint8>& OutBlockedMask) const = 0;

	/** 采样指定局部坐标 (LocalX, LocalY) 对应的 2.5D 表面高度 Z */
	virtual double SampleSurfaceHeightZ(double LocalX, double LocalY) const = 0;

	/**
	 * 按世界空间包围盒局部刷新静态阻挡与 2.5D 高度缓存
	 * @return 若有受影响网格返回 true，并通过 OutMinX..OutMaxY 输出脏区网格范围
	 */
	virtual bool RefreshBounds(
		const FBox& WorldBounds,
		int32& OutMinX,
		int32& OutMinY,
		int32& OutMaxX,
		int32& OutMaxY)
	{
		return false;
	}
};

#pragma endregion

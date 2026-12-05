// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "StaticProvider/TcnStaticNavProvider.h"
#include "Types/TcnConstants.h"

class UWorld;

#pragma region RecastNavProvider

/**
 * 基于 UE 公开 NavigationSystem API（UNavigationSystemV1::ProjectPointToNavigation）的 2.5D 静态导航提供者
 * 初始化时逐格投影预缓存 StaticBlockedMask 与 SurfaceHeightZ，30Hz 运行期零引擎寻路查询开销。
 * 严禁引入 DetourCrowd 或 Detour 私有头。
 */
class TIREFLYCOMBATNAVIGATION_API FTcnRecastNavProvider final : public ITcnStaticNavProvider
{
public:
	FTcnRecastNavProvider();

	/**
	 * 从指定 UWorld 的 ARecastNavMesh 初始化静态阻挡与 2.5D 高度缓存
	 * 当 World 无有效 NavigationSystem 或无已烘焙 NavMesh 时，输出 Warning 日志并安全回退为全可通行平地。
	 */
	void Initialize(
		UWorld* InWorld,
		int32 InGridWidth,
		int32 InGridHeight,
		double InCellSize,
		const FVector& InBoardOrigin,
		const FVector& InQueryExtent = FVector(16.0, 16.0, 500.0));

	/** 是否成功绑定并投影到了有效烘焙 NavMesh（false 表示当前处于平地安全回退模式） */
	FORCEINLINE bool HasValidNavMesh() const { return bHasValidNavMesh; }

	/** 返回关联的世界棋盘原点 */
	FORCEINLINE const FVector& GetBoardOrigin() const { return BoardOrigin; }

	/** 返回缓存的 2.5D 表面高度数组（供 Debug 绘制对齐地面使用） */
	FORCEINLINE const TArray<double>& GetSurfaceHeightCache() const { return SurfaceHeightZ; }

	//~ Begin ITcnStaticNavProvider Interface
	virtual double GetCellSize() const override;
	virtual int32 GetGridWidth() const override;
	virtual int32 GetGridHeight() const override;
	virtual double GetBoardOriginZ() const override;
	virtual bool IsStaticBlockedCell(int32 CellX, int32 CellY) const override;
	virtual void FillInitialStaticBlockedMask(TArray<uint8>& OutBlockedMask) const override;
	virtual double SampleSurfaceHeightZ(double LocalX, double LocalY) const override;
	virtual bool RefreshBounds(
		const FBox& WorldBounds,
		int32& OutMinX,
		int32& OutMinY,
		int32& OutMaxX,
		int32& OutMaxY) override;
	//~ End ITcnStaticNavProvider Interface

private:
	/** 将缓存全部重置为平地可通行回退状态 */
	void FillFlatFallback();

	/** 投影单个细栅格并写入缓存；返回是否命中有效 NavMesh */
	bool SampleSingleCell(class UNavigationSystemV1* NavSys, int32 CellX, int32 CellY);

	TWeakObjectPtr<UWorld> CachedWorld;
	int32 GridWidth = TcnConstants::DefaultGridWidth;
	int32 GridHeight = TcnConstants::DefaultGridHeight;
	double CellSize = TcnConstants::DefaultCellSize;
	FVector BoardOrigin = FVector::ZeroVector;
	FVector QueryExtent = FVector(16.0, 16.0, 500.0);
	bool bHasValidNavMesh = false;

	TArray<uint8> StaticBlockedMask;
	TArray<double> SurfaceHeightZ;
};

#pragma endregion

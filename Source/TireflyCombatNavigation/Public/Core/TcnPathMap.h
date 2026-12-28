// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/TcnUnitRecord.h"
#include "StaticProvider/TcnStaticNavProvider.h"
#include "Types/TcnNavTypes.h"
#include "Types/TcnSpatialTypes.h"

#pragma region FootprintRect

/** 网格空间轴对齐矩形（含边界） */
struct FTcnGridRect
{
	int32 MinX = 0;
	int32 MinY = 0;
	int32 MaxX = -1;
	int32 MaxY = -1;
};

#pragma endregion

#pragma region PathMap

/**
 * 底层细栅格动态占位图与 3 层 2x2 静态宏观寻路金字塔（对应 pathmap.js）
 * 严格遵循动静隔离铁律：仅静态地形与动态墙写入 StaticMask/StaticRefCount 并进入金字塔，动态单位仅在细栅格列表生效。
 */
class TIREFLYCOMBATNAVIGATION_API FTcnPathMap
{
public:
	FTcnPathMap();

	// 返回当前动态对象所属的模拟身份，不随普通固定帧推进变化。
	int64 GetSimulationId() const { return SimulationId; }

	// 保留静态覆盖与地形，释放上一次模拟使用的临时数据并更换动态对象作用域。
	void ResetDynamicState();

	// 返回使用句柄独立管理的静态矩形数。
	int32 GetStaticObstacleCount() const { return StaticObstacles.Num() - FreeStaticObstacleIndices.Num(); }

	// 返回新增矩形的身份，未覆盖任何格或参数非法时返回无效句柄。
	FTcnStaticObstacleHandle AddStaticObstacle(const FTcnStaticObstacleParams& LocalParams);

	// 返回是否整块替换成功，失败时保持原来的覆盖。
	bool ReplaceStaticObstacle(FTcnStaticObstacleHandle Handle, const FTcnStaticObstacleParams& LocalParams);

	// 仅撤销对应矩形的阻挡引用，返回句柄是否仍有效。
	bool RemoveStaticObstacle(FTcnStaticObstacleHandle Handle);

	// 重新栅格化已登记矩形，返回是否刷新成功。
	bool RefreshStaticObstacle(FTcnStaticObstacleHandle Handle);

	// 返回句柄是否有效。按行优先顺序复制当前的实际覆盖格。
	bool TryGetObstacleCells(FTcnStaticObstacleHandle Handle, TArray<FIntPoint>& OutCells) const;

	/**
	 * @param Cell 零基局部格号
	 * @param Units 当前世界的单位记录，用于区分当前位置与预留
	 * @param OutInfo 仅填写本层持有的阻挡和占位，坐标、高度和来源由上层补齐
	 * @return 格号是否在图内。
	 */
	bool ReadCellLayers(FIntPoint Cell, TConstArrayView<FTcnUnitRecord> Units, FTcnCellInfo& OutInfo) const;

	// 仅更新动态通行层，不污染基础地形和宏观寻路金字塔。
	void ChangeLandingCoverage(TConstArrayView<int32> CellIndices, bool bReserve);

	/**
	 * @param GridSize 导航格列数与行数
	 * @param InCellSize 格长
	 * @param Extent 实际长宽，零向量表示整个网格
	 * @return 网格能覆盖场地且末行、末列均有实际面积时返回真。
	 */
	static bool HasValidCoverage(FIntPoint GridSize, double InCellSize, FVector2D Extent);

	/** 从静态导航提供者初始化尺寸、静态阻挡与 3 层金字塔 */
	void InitializeFromProvider(const ITcnStaticNavProvider& Provider, FVector2D InPhysicalSize = FVector2D::ZeroVector);

	/**
	 * @param InWidth 横向格数
	 * @param InHeight 纵向格数
	 * @param InCellSize 导航格边长
	 * @param InPhysicalSize 精确外框，默认铺满网格
	 */
	void Reset(
		int32 InWidth,
		int32 InHeight,
		double InCellSize = TcnConstants::DefaultCellSize,
		FVector2D InPhysicalSize = FVector2D::ZeroVector);

	FORCEINLINE int32 GetWidth() const { return Width; }
	FORCEINLINE int32 GetHeight() const { return Height; }
	FORCEINLINE int32 GetSize() const { return Size; }
	FORCEINLINE double GetCellSize() const { return CellSize; }
	FORCEINLINE double GetWorldWidth() const { return PhysicalSize.X; }
	FORCEINLINE double GetWorldHeight() const { return PhysicalSize.Y; }

	// 返回完整碰撞圆能否容纳在物理边界内。仅抵消局部和世界坐标往返的浮点误差。
	bool ContainsCircle(FVector2D Center, double Radius) const
	{
		return Radius > 0.0 && Radius * 2.0 <= FMath::Min(PhysicalSize.X, PhysicalSize.Y) &&
			Center.X >= Radius - UE_DOUBLE_SMALL_NUMBER && Center.Y >= Radius - UE_DOUBLE_SMALL_NUMBER &&
			Center.X <= PhysicalSize.X - Radius + UE_DOUBLE_SMALL_NUMBER &&
			Center.Y <= PhysicalSize.Y - Radius + UE_DOUBLE_SMALL_NUMBER;
	}

	// 返回已登记单位最靠近请求位置的界内圆心，不能用于修正注册输入。
	FVector2D ClampCircleCenter(FVector2D Center, double Radius) const
	{
		return FVector2D(
			FMath::Clamp(Center.X, Radius, PhysicalSize.X - Radius),
			FMath::Clamp(Center.Y, Radius, PhysicalSize.Y - Radius));
	}

	FORCEINLINE int32 WorldToGridX(double WorldX) const
	{
		return FMath::Clamp(TcnConstants::FloorGridCoordinate(WorldX / CellSize), 0, Width - 1);
	}

	FORCEINLINE int32 WorldToGridY(double WorldY) const
	{
		return FMath::Clamp(TcnConstants::FloorGridCoordinate(WorldY / CellSize), 0, Height - 1);
	}

	FORCEINLINE double GridToWorldX(int32 GridX) const
	{
		return TcnConstants::GridCenter(GridX, CellSize, PhysicalSize.X);
	}

	FORCEINLINE double GridToWorldY(int32 GridY) const
	{
		return TcnConstants::GridCenter(GridY, CellSize, PhysicalSize.Y);
	}

	FORCEINLINE bool InBounds(int32 GridX, int32 GridY) const
	{
		return GridX >= 0 && GridY >= 0 && GridX < Width && GridY < Height;
	}

	/** 按 4 档离散碰撞分档计算单位在世界坐标下的细栅格占据矩形 */
	FTcnGridRect ComputeUnitRect(double WorldX, double WorldY, double CollisionRadius) const;

	/** 分配/释放 Footprint 池槽位 */
	int32 AllocateFootprint(uint32 OwnerUnitIndex, bool bIsStatic = false);
	void ReleaseFootprint(int32 FootprintId);
	FTcnFootprint* GetFootprint(int32 FootprintId);
	const FTcnFootprint* GetFootprint(int32 FootprintId) const;

	/** 写入/移除细栅格 Footprint */
	void InsertFootprint(int32 FootprintId, int32 MinX, int32 MinY, int32 MaxX, int32 MaxY);
	void RemoveFootprint(int32 FootprintId);

	/** 将单位 Footprint 更新或预留到指定世界坐标 */
	void ReserveUnitFootprintAt(int32 FootprintId, double WorldX, double WorldY, double CollisionRadius);

	/** 增加/减少 Footprint 的 IgnoreCount（建议通过 FTcnFootprintIgnoreScope RAII 守卫调用） */
	void IncrementIgnoreCount(int32 FootprintId);
	void DecrementIgnoreCount(int32 FootprintId);

	/** 添加矩形静态障碍（网格坐标） */
	void AddStaticObstacleRect(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY);

	/** 从静态提供者增量同步指定矩形区域的静态地形阻挡（兼容活跃动态墙引用计数） */
	void SyncStaticTerrainRect(const ITcnStaticNavProvider& Provider, int32 MinX, int32 MinY, int32 MaxX, int32 MaxY);

	/** 添加/移除动态旋转 OBB 墙体（引用计数 + 局部金字塔刷新） */
	FTcnDynamicWallHandle AddDynamicWall(const FTcnDynamicWallParams& Params);
	bool RemoveDynamicWall(FTcnDynamicWallHandle Handle);
	void ClearDynamicWalls();

	/** 查询动态墙体记录 */
	const FTcnDynamicWallRecord* GetDynamicWall(FTcnDynamicWallHandle Handle) const;
	FTcnDynamicWallRecord* GetDynamicWallMutable(FTcnDynamicWallHandle Handle);
	const TArray<FTcnDynamicWallRecord>& GetDynamicWallRecords() const { return DynamicWalls; }
	int32 GetActiveDynamicWallCount() const { return ActiveDynamicWallCount; }

	/** 是否存在任何静态地形障碍或活跃动态墙体 */
	bool HasAnyStaticBlockers() const { return StaticBlockedCellCount > 0 || ActiveDynamicWallCount > 0; }

	/** 查询单格静态阻挡（仅静态掩码与 bIsStatic Footprint） */
	bool IsCellStaticBlocked(int32 GridX, int32 GridY) const;

	/** 查询单格静态掩码（不含动态单位，供局部 A* 1 格缓冲快速读取） */
	FORCEINLINE bool IsStaticMaskBlocked(int32 GridX, int32 GridY) const
	{
		if (!InBounds(GridX, GridY))
		{
			return true;
		}
		return StaticMask[GridY * Width + GridX] != 0u;
	}

	/** 查询单格动态阻挡（静态掩码 + 所有有效且未忽略的 Footprint） */
	bool IsCellDynamicBlocked(int32 GridX, int32 GridY) const;

	/** 按碰撞档位检查以 (GridX, GridY) 为中心的区域是否可通行（局部 A* 用） */
	bool IsCenterPassableDynamic(int32 GridX, int32 GridY, int32 Tier) const;

	/** 扫掠收集挡路单位槽位索引（使用 QueryStamp 去重） */
	void SweepCollectBlockers(
		double WorldX,
		double WorldY,
		double CollisionRadius,
		uint32 SelfUnitIndex,
		uint32 TargetUnitIndex,
		TArray<uint32>& OutBlockerUnitIndices,
		bool& bOutStaticBlocked);

	/** 按档位外框（3x3 ~ 6x6）检查是否已紧贴目标单位 */
	bool IsNearTarget(double UnitX, double UnitY, double UnitCollisionRadius, int32 TargetFootprintId) const;

	/** 统计当前在图中但归属单位无效的幽灵 Footprint 数量（红线自检） */
	int32 CountActiveUnitFootprintsInMap() const;

	/** 全量或局部刷新 3 层 2x2 静态宏观金字塔 */
	void RebuildPyramid();
	void StampPyramidRect(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY);

	/** 获取金字塔指定层尺寸与数据（Level = 0, 1, 2） */
	FORCEINLINE int32 GetPyramidWidth(int32 Level) const { return PyrWidth[Level]; }
	FORCEINLINE int32 GetPyramidHeight(int32 Level) const { return PyrHeight[Level]; }
	FORCEINLINE const TArray<uint8>& GetPyramidLayer(int32 Level) const { return Pyramid[Level]; }

	/** 只读访问动态墙与单位占位记录（供 DebugDraw 模块绘制） */
	FORCEINLINE const TArray<FTcnDynamicWallRecord>& GetDynamicWalls() const { return DynamicWalls; }
	FORCEINLINE const TArray<FTcnFootprint>& GetFootprints() const { return Footprints; }

private:
	// 保留实际写入的格号，撤销不依赖重复的浮点几何判定。
	struct FStaticObstacle
	{
		// 槽位重用时递增。
		uint32 Generation = 0;

		// 刷新时使用原始局部矩形。
		FTcnStaticObstacleParams Params;

		// 空列表代表已释放。
		TArray<int32> CoveredCells;

		// 用于局部更新寻路金字塔。
		FTcnGridRect Bounds;
	};

	// 返回能否完整生成覆盖，计算期间不触碰路径图。
	bool RasterizeObstacle(const FTcnStaticObstacleParams& Params, FStaticObstacle& OutObstacle) const;

	// 返回指定代际是否仍占用该槽。
	bool HasStaticObstacle(FTcnStaticObstacleHandle Handle) const;

	// 原子替换前后只刷新各自包围盒。
	void StampObstacle(const FStaticObstacle& Obstacle, bool bAdd);

	// 地形、障碍和墙共用总引用，并据此维护寻路掩码。
	void ChangeBlockerCount(int32 CellIndex, bool bAdd);

	// 为地形刷新保留一份计数空间，防止重叠层溢出后变为可行走格。
	bool CanAddBlocker(int32 CellIndex) const;

	// 手工障碍与动态墙分层计数，总计数仍供查询与原有寻路使用。
	TArray<uint16> StaticObstacleRefCount;
	// 槽位在障碍生命周期内保持稳定。
	TArray<FStaticObstacle> StaticObstacles;
	// 释放后保留代数，供再次分配。
	TArray<int32> FreeStaticObstacleIndices;

	// 两个不重叠的圆也可能覆盖同一个导航格，撤销时不能清掉其他预留。
	TArray<int32> LandingCellCounts;

	// 本次模拟的不可复用身份。
	int64 SimulationId = 0;

	int32 Width = TcnConstants::DefaultGridWidth;
	int32 Height = TcnConstants::DefaultGridHeight;
	int32 Size = TcnConstants::DefaultGridWidth * TcnConstants::DefaultGridHeight;
	double CellSize = TcnConstants::DefaultCellSize;
	// 保留最后一行或一列的实际长度，避免向上取整改变战场边界。
	FVector2D PhysicalSize = FVector2D::ZeroVector;

	TArray<uint8> StaticMask;
	TArray<uint8> BaseStaticTerrainMask;
	TArray<uint16> StaticRefCount;
	int32 StaticBlockedCellCount = 0;

	TArray<TArray<int32>> Cells;
	TArray<FTcnFootprint> Footprints;
	TArray<int32> FreeFootprintIds;
	uint32 QueryStamp = 1u;

	int32 PyrWidth[3] = { 0, 0, 0 };
	int32 PyrHeight[3] = { 0, 0, 0 };
	TArray<uint8> Pyramid[3];

	TArray<FTcnDynamicWallRecord> DynamicWalls;
	TArray<uint32> FreeWallIndices;
	int32 ActiveDynamicWallCount = 0;
};

#pragma endregion

#pragma region IgnoreScope

/** RAII IgnoreCount 守卫，确保任意退出路径均对称恢复 Footprint 忽略计数 */
struct FTcnFootprintIgnoreScope
{
	FTcnPathMap* Map = nullptr;
	int32 FootprintId = INDEX_NONE;

	FTcnFootprintIgnoreScope(FTcnPathMap* InMap, int32 InFootprintId)
		: Map(InMap)
		, FootprintId(InFootprintId)
	{
		if (Map && FootprintId != INDEX_NONE)
		{
			Map->IncrementIgnoreCount(FootprintId);
		}
	}

	~FTcnFootprintIgnoreScope()
	{
		if (Map && FootprintId != INDEX_NONE)
		{
			Map->DecrementIgnoreCount(FootprintId);
		}
	}

	FTcnFootprintIgnoreScope(const FTcnFootprintIgnoreScope&) = delete;
	FTcnFootprintIgnoreScope& operator=(const FTcnFootprintIgnoreScope&) = delete;
};

#pragma endregion

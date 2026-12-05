// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/TcnUnitRecord.h"
#include "StaticProvider/TcnStaticNavProvider.h"
#include "Types/TcnNavTypes.h"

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

	/** 从静态导航提供者初始化尺寸、静态阻挡与 3 层金字塔 */
	void InitializeFromProvider(const ITcnStaticNavProvider& Provider);

	/** 按指定尺寸重置为空图 */
	void Reset(int32 InWidth, int32 InHeight, double InCellSize = TcnConstants::DefaultCellSize);

	FORCEINLINE int32 GetWidth() const { return Width; }
	FORCEINLINE int32 GetHeight() const { return Height; }
	FORCEINLINE int32 GetSize() const { return Size; }
	FORCEINLINE double GetCellSize() const { return CellSize; }
	FORCEINLINE double GetWorldWidth() const { return static_cast<double>(Width) * CellSize; }
	FORCEINLINE double GetWorldHeight() const { return static_cast<double>(Height) * CellSize; }

	FORCEINLINE int32 WorldToGridX(double WorldX) const
	{
		return FMath::Clamp(FMath::FloorToInt(WorldX / CellSize), 0, Width - 1);
	}

	FORCEINLINE int32 WorldToGridY(double WorldY) const
	{
		return FMath::Clamp(FMath::FloorToInt(WorldY / CellSize), 0, Height - 1);
	}

	FORCEINLINE double GridToWorldX(int32 GridX) const
	{
		return (static_cast<double>(GridX) + 0.5) * CellSize;
	}

	FORCEINLINE double GridToWorldY(int32 GridY) const
	{
		return (static_cast<double>(GridY) + 0.5) * CellSize;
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
	int32 Width = TcnConstants::DefaultGridWidth;
	int32 Height = TcnConstants::DefaultGridHeight;
	int32 Size = TcnConstants::DefaultGridWidth * TcnConstants::DefaultGridHeight;
	double CellSize = TcnConstants::DefaultCellSize;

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

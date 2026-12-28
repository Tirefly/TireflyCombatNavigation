// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/TcnSpatialTypes.h"
#include "TcnNavWorldState.generated.h"



// 单次查询的值副本。世界身份跨重置保留，SimulationId 每次清场都会变化。
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnNavWorldState
{
	GENERATED_BODY()

	// 以下数据是否来自当前有效的导航世界。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	bool bValid = false;

	// 所属静态场地。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	FTcnNavWorldHandle WorldHandle;

	// 只用于识别当前模拟，不能作为稳定排序键或持久化编号。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	int64 SimulationId = 0;

	// 局部最小角的世界坐标。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	FVector BoardOrigin = FVector::ZeroVector;

	// 相对世界 X 轴的水平角度。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	double BoardYawDegrees = 0.0;

	// 实际物理外框长宽。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	FVector2D PhysicalSize = FVector2D::ZeroVector;

	// 导航列数和行数，包含不足一个格的末列和末行。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	FIntPoint GridSize = FIntPoint::ZeroValue;

	// 导航格边长。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	double CellSize = 0.0;

	// 运行时实际使用的静态地面来源。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	ETcnGroundSource GroundSource = ETcnGroundSource::GS_Invalid;

	// 以句柄管理的静态矩形数量。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	int32 StaticObstacleCount = 0;

	// 当前帧号、时间、单位、动态墙及登记前预留等统计。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	FTcnWorldDiagnostics Diagnostics;

	// 为真时世界由子系统按时间推进，为假时由调用方手动推进。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	bool bAutoTick = false;

	// 尚未消费的固定步进时间，单位为秒。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	double FixedAccumulator = 0.0;

	// 保存了上一帧位姿的单位数。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	int32 InterpolationCount = 0;

	// 当前存储的编队集群数。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	int32 ClusterCount = 0;

	// 当前单位剩余局部和宏观路点总数。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	int32 PathPointCount = 0;

	// 图中实际活跃的单位占位数，含强制移动的终点。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	int32 UnitFootprintCount = 0;

	// 处于强制移动落点预留状态的单位数。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	int32 ForcedReservationCount = 0;

	// 还未开始派发的事件数量，包括已从内核取出、尚未广播的事件。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	int32 PendingEventCount = 0;

	// 当帧局部寻路已消耗的扩展节点数。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	int32 LocalBudgetUsed = 0;
};



// 用同一次重置操作前后的值证明复用边界。失败时不返回任何其他场地的信息。
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnNavResetResult
{
	GENERATED_BODY()

	// 是否已经重置指定场地。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	bool bSuccess = false;

	// 清场前状态。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	FTcnNavWorldState Before;

	// 完成清场并切换到新模拟后的状态。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Lifecycle")
	FTcnNavWorldState After;
};

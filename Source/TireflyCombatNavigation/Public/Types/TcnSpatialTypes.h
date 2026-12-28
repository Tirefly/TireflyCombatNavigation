// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/TcnLandingTypes.h"
#include "Types/TcnNavTypes.h"
#include "TcnSpatialTypes.generated.h"



// 描述当前实际提供高度的缓存来源，不能仅凭创建参数判断是否命中导航网格。
UENUM(BlueprintType)
enum class ETcnGroundSource : uint8
{
	GS_Invalid = 0 UMETA(DisplayName = "无效", ToolTip = "导航实例无效或提供者未声明来源"),
	GS_Recast = 1 UMETA(DisplayName = "导航网格", ToolTip = "已命中导航网格，未命中的格子标记为地形阻挡"),
	GS_Plane = 2 UMETA(DisplayName = "指定平面", ToolTip = "显式选用基准高度平面"),
	GS_PlaneFallback = 3 UMETA(DisplayName = "平面回退", ToolTip = "未能采样导航网格，使用基准高度平面"),
};



// 宿主持有的障碍身份。槽位复用或世界重建后旧句柄不可操作新障碍。
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnStaticObstacleHandle
{
	GENERATED_BODY()

	// 世界作用域由子系统填写，内核仅检查槽位与代数。
	UPROPERTY(Transient)
	FTcnNavWorldHandle World;

	// 未分配时为无效索引。
	UPROPERTY(Transient)
	int32 Index = INDEX_NONE;

	// 零表示尚未使用。
	UPROPERTY(Transient)
	uint32 Generation = 0;

	// 返回是否为已分配的句柄格式，不保证障碍仍存在。
	bool IsValid() const { return Index >= 0 && Generation != 0; }

	// 返回两个句柄是否指向同一代障碍。
	bool operator==(const FTcnStaticObstacleHandle& Other) const
	{
		return World == Other.World && Index == Other.Index && Generation == Other.Generation;
	}
};



// 子系统以世界空间接收，内核以场地局部空间接收。矩形与格子仅接触边线时不新增阻挡。
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnStaticObstacleParams
{
	GENERATED_BODY()

	// 水平中心位置，单位为厘米。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|StaticObstacle")
	FVector2D Center = FVector2D::ZeroVector;

	// 沿矩形自身 X、Y 轴的完整边长，单位为厘米。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|StaticObstacle")
	FVector2D Size = FVector2D::ZeroVector;

	// 与中心使用同一坐标空间，单位为度。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|StaticObstacle")
	double YawDegrees = 0.0;
};



// 单格查询的独立副本。地形阻挡、静态矩形和动态墙可在同一格叠加。
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnCellInfo
{
	GENERATED_BODY()

	// 零基局部格号。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	FIntPoint Cell = FIntPoint(INDEX_NONE, INDEX_NONE);

	// 最后一格若不完整，取实际面积中心。无地面投影时 Z 为基准高度。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	FVector WorldCenter = FVector::ZeroVector;

	// 当前静态层使用的地面来源。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	ETcnGroundSource GroundSource = ETcnGroundSource::GS_Invalid;

	// 地形提供者返回不可走，例如该格没有有效投影。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	bool bTerrainBlocked = false;

	// 由手工矩形或静态占位阻挡。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	bool bStaticBlocked = false;

	// 由动态墙阻挡。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	bool bDynamicBlocked = false;

	// 不考虑单位和预留时，地面单格可行走。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	bool bPassable = false;

	// 包括单位和预留在内的单格通行结果。不同体型的路径另按各自占位计算。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	bool bFree = false;

	// 实际覆盖此格的矩形层数，包含旧的按格追加接口。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	int32 StaticObstacleCount = 0;

	// 实际覆盖此格的动态墙层数。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	int32 DynamicWallCount = 0;

	// 已插入路径图的地面单位。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	TArray<FTcnUnitHandle> Occupants;

	// 预留下落位置的强制移动单位，途中不再计入原位置占位。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	TArray<FTcnUnitHandle> Reservations;

	// 未登记单位持有的落点，按真实碰撞圆与格子的交叠列出。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Cell")
	TArray<FTcnLandingHandle> LandingReservations;
};



// 真实指令及剩余路径，不触发寻路、不消耗预算。所有位置按世界坐标返回。
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnPathInfo
{
	GENERATED_BODY()

	// 当前指令。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Path")
	ETcnOrderType OrderType = ETcnOrderType::None;

	// 仍然有效的追击对象，其他情况为无效句柄。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Path")
	FTcnUnitHandle Target;

	// 是否存在可用的移动或追击目标。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Path")
	bool bHasGoal = false;

	// 当前指令按移动单位半径约束后的目标。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Path")
	FVector WorldGoal = FVector::ZeroVector;

	// 当前是否已预约强制位移落点。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Path")
	bool bHasReservation = false;

	// 强制位移结束时预期落点。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Path")
	FVector ReservedLanding = FVector::ZeroVector;

	// 未消费的局部路径点，按前进顺序排列。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Path")
	TArray<FVector> LocalPath;

	// 未消费的宏观路径点，按前进顺序排列。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Path")
	TArray<FVector> MacroPath;
};

// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/TcnHandles.h"
#include "TcnLandingTypes.generated.h"



// 选点方式由调用方显式指定。严格模式永远不自动寻找替代点。
UENUM(BlueprintType)
enum class ETcnLandingMode : uint8
{
	LM_Exact = 0 UMETA(DisplayName = "指定点", ToolTip = "只检查指定位置"),
	LM_Nearby = 1 UMETA(DisplayName = "范围内邻近点", ToolTip = "在指定半径内寻找最近的合法圆心"),
	LM_Shorten = 2 UMETA(DisplayName = "沿线缩短", ToolTip = "只在起点至指定点的线段上缩短距离"),
};



// 几何拒绝与凭据拒绝分开，调用方据此决定后续流程。
UENUM(BlueprintType)
enum class ETcnLandingReason : uint8
{
	LR_Success = 0 UMETA(DisplayName = "成功", ToolTip = "请求已完成"),
	LR_InvalidWorld = 1 UMETA(DisplayName = "无效世界", ToolTip = "指定导航世界不存在"),
	LR_InvalidRequest = 2 UMETA(DisplayName = "参数无效", ToolTip = "请求标识、半径或坐标等无效"),
	LR_OutsideBounds = 3 UMETA(DisplayName = "整圆越界", ToolTip = "完整碰撞圆无法放入物理外框"),
	LR_Terrain = 4 UMETA(DisplayName = "地形阻挡", ToolTip = "碰撞圆与不可通行地形相交"),
	LR_StaticObstacle = 5 UMETA(DisplayName = "静态阻挡", ToolTip = "碰撞圆与静态障碍覆盖范围相交"),
	LR_DynamicWall = 6 UMETA(DisplayName = "动态墙", ToolTip = "碰撞圆与动态墙覆盖范围相交"),
	LR_Occupied = 7 UMETA(DisplayName = "单位占用", ToolTip = "与已登记单位的碰撞圆重叠"),
	LR_Reserved = 8 UMETA(DisplayName = "已预留", ToolTip = "与受保护的落点重叠"),
	LR_NoLocation = 9 UMETA(DisplayName = "无合法位置", ToolTip = "允许范围内没有可用落点"),
	LR_DuplicateRequest = 10 UMETA(DisplayName = "重复申请", ToolTip = "当前请求已经持有一份预留"),
	LR_InvalidReservation = 11 UMETA(DisplayName = "凭据失效", ToolTip = "预留已释放、已消费或场地发生变化"),
	LR_WrongOwner = 12 UMETA(DisplayName = "归属不符", ToolTip = "请求或所属世界与该凭据不匹配"),
};



// 不包含已登记单位句柄。子系统接口按世界 XY 处理，内核按局部 XY 处理。
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnLandingQuery
{
	GENERATED_BODY()

	// 期望圆心，输入高度不参与选点。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Landing")
	FVector DesiredLocation = FVector::ZeroVector;

	// 沿线模式的原始起点。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Landing")
	FVector DirectionOrigin = FVector::ZeroVector;

	// 完整碰撞圆半径，必须大于零。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Landing")
	double CollisionRadius = 0.0;

	// 邻近模式允许圆心偏离期望点的最大距离。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Landing")
	double SearchRadius = 0.0;

	// 默认不得改点。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tirefly|CombatNavigation|Landing")
	ETcnLandingMode Mode = ETcnLandingMode::LM_Exact;
};



// 值类型凭据。外部只传回完整凭据，不能指定内部编号。
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnLandingHandle
{
	GENERATED_BODY()

	// 子系统设置所属世界。
	UPROPERTY(Transient)
	FTcnNavWorldHandle World;

	// 同一导航世界重置不会重复分配旧编号。
	UPROPERTY(Transient)
	int64 Serial = 0;

	// 区分不同世界和同一场地的不同模拟。
	UPROPERTY(Transient)
	int64 Scope = 0;

	// 返回是否已分配，不替代所属世界的存活检查。
	bool IsValid() const { return Serial > 0 && Scope > 0; }

	// 返回是否为同一份凭据。
	bool operator==(const FTcnLandingHandle& Other) const
	{
		return World == Other.World && Serial == Other.Serial && Scope == Other.Scope;
	}
};



// 所有变更均显式返回本次操作的结果，不暴露内核指针。
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnLandingResult
{
	GENERATED_BODY()

	// 仅当前操作成功时为真。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Landing")
	bool bSuccess = false;

	// 当前操作的拒绝原因。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Landing")
	ETcnLandingReason Reason = ETcnLandingReason::LR_InvalidWorld;

	// 成功时为实际落点，Z 为采样的绝对高度。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Landing")
	FVector Location = FVector::ZeroVector;

	// 仅成功预留时返回有效凭据。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Landing")
	FTcnLandingHandle Reservation;

	// 仅成功提交时返回已登记单位。
	UPROPERTY(BlueprintReadOnly, Category = "Tirefly|CombatNavigation|Landing")
	FTcnUnitHandle Unit;
};

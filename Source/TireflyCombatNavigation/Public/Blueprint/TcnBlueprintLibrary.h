// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Types/TcnHandles.h"
#include "Types/TcnNavTypes.h"
#include "TcnBlueprintLibrary.generated.h"

#pragma region BlueprintLibrary

/**
 * TireflyCombatNavigation 纯反射工具函数库（适配 Blueprint 与 SoloAS）
 * 严格遵循值类型返回规范，不返回 const FStruct&。
 */
UCLASS()
class TIREFLYCOMBATNAVIGATION_API UTcnBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 检查导航世界句柄是否有效 */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Handle")
	static bool IsNavWorldHandleValid(FTcnNavWorldHandle Handle);

	/** 比较两个导航世界句柄是否相等 */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Handle", meta = (DisplayName = "Equal (TcnNavWorldHandle)", CompactNodeTitle = "=="))
	static bool EqualEqual_NavWorldHandle(FTcnNavWorldHandle A, FTcnNavWorldHandle B);

	/** 检查导航单位句柄是否有效 */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Handle")
	static bool IsUnitHandleValid(FTcnUnitHandle Handle);

	/** 比较两个导航单位句柄是否相等 */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Handle", meta = (DisplayName = "Equal (TcnUnitHandle)", CompactNodeTitle = "=="))
	static bool EqualEqual_UnitHandle(FTcnUnitHandle A, FTcnUnitHandle B);

	/** 检查动态墙体句柄是否有效 */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Handle")
	static bool IsDynamicWallHandleValid(FTcnDynamicWallHandle Handle);

	/** 比较两个动态墙体句柄是否相等 */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Handle", meta = (DisplayName = "Equal (TcnDynamicWallHandle)", CompactNodeTitle = "=="))
	static bool EqualEqual_DynamicWallHandle(FTcnDynamicWallHandle A, FTcnDynamicWallHandle B);

	/** 计算两个 2D 圆形单位之间的边缘到边缘距离（负值表示重叠深度） */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Math")
	static double ComputeEdgeDistance2D(FVector LocationA, double RadiusA, FVector LocationB, double RadiusB);

	/** 检查 NavFlags 位掩码是否包含指定标志 */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Flags")
	static bool HasNavFlag(int32 NavFlags, int32 FlagMask);

	/** 获取 Arrived 导航标志位 */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Flags")
	static int32 GetNavFlagArrived();

	/** 获取 Blocked 导航标志位 */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Flags")
	static int32 GetNavFlagBlocked();

	/** 获取 Partial 导航标志位 */
	UFUNCTION(BlueprintPure, Category = "TireflyCombatNavigation|Flags")
	static int32 GetNavFlagPartial();
};

#pragma endregion

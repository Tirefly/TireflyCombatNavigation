// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Types/TcnHandles.h"
#include "TcnDebugDrawSubsystem.generated.h"

class FTcnNavWorld;
struct FTcnBoardTransform;

#pragma region DebugDrawSubsystem

/**
 * 战斗导航 3D 调试绘制子系统（位于独立 Debug 模块）：
 * 全部由 tcn.Debug.* 控制台变量控制，默认全关（零绘制开销）。
 */
UCLASS()
class TIREFLYCOMBATNAVIGATIONDEBUG_API UTcnDebugDrawSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// ~Begin FTickableGameObject Interface
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual ETickableTickType GetTickableTickType() const override;
	virtual bool IsTickable() const override;
	// ~End FTickableGameObject Interface

	/** 是否存在任意已开启的导航调试绘制开关 */
	UFUNCTION(BlueprintPure, Category = "Tirefly|CombatNavigation|Debug")
	static bool IsAnyDebugDrawEnabled();

private:
	/**
	 * @param World 调试绘制所在世界
	 * @param NavWorld 只读内核
	 * @param Board 地面采样使用的同一场地变换
	 */
	void DrawNavWorld(
		UWorld* World,
		const FTcnNavWorld& NavWorld,
		const FTcnBoardTransform& Board) const;
};

#pragma endregion

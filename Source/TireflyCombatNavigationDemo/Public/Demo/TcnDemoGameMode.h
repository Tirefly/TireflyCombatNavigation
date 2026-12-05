// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TcnDemoGameMode.generated.h"

#pragma region DemoGameMode

/**
 * 3D 战斗导航演示 GameMode：
 * - 默认装配 ATcnDemoCameraPawn / ATcnDemoPlayerController / ATcnDemoHud；
 * - BeginPlay 时自动查找关卡中的 ATcnDemoArenaActor，若不存在则在原点自动生成一个。
 */
UCLASS()
class TIREFLYCOMBATNAVIGATIONDEMO_API ATcnDemoGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATcnDemoGameMode();

	// ~Begin AGameModeBase Interface
	virtual void BeginPlay() override;
	// ~End AGameModeBase Interface
};

#pragma endregion

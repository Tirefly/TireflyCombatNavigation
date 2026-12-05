// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "TcnDemoHud.generated.h"

#pragma region DemoHud

/**
 * 2D Canvas 覆盖层 HUD：
 * - 绘制每个存活单位头顶血条与法力条（满蓝高亮、选中绿框）；
 * - 绘制 RTS 左键拖拽绿色选框；
 * - 在 A 键攻击移动模式下于光标旁绘制红色攻击提示环。
 */
UCLASS()
class TIREFLYCOMBATNAVIGATIONDEMO_API ATcnDemoHud : public AHUD
{
	GENERATED_BODY()

public:
	// ~Begin AHUD Interface
	virtual void DrawHUD() override;
	// ~End AHUD Interface
};

#pragma endregion

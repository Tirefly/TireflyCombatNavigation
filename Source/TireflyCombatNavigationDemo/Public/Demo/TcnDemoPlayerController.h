// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TcnDemoPlayerController.generated.h"

class ATcnDemoArenaActor;
class ATcnDemoCameraPawn;

#pragma region DemoPlayerController

/**
 * RTS 演示玩家控制器：
 * - 左键点选 / 绿色框选 / Shift 加选 / 双击选中同阵营同兵种；
 * - 右键布阵调位 / 移动 / 集火；
 * - 快捷键 A（攻击移动）、S（停止）、H（原地坚守）、ESC（取消/清选）、Space（相机复位）、Delete（删除选中）；
 * - WASD / 方向键平移、中键拖屏、滚轮缩放。
 */
UCLASS()
class TIREFLYCOMBATNAVIGATIONDEMO_API ATcnDemoPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ATcnDemoPlayerController();

	// ~Begin APlayerController Interface
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PlayerTick(float DeltaTime) override;
	// ~End APlayerController Interface

	/** 绑定或自动查找当前关卡的 ATcnDemoArenaActor */
	void BindArenaActor(ATcnDemoArenaActor* InArena);
	ATcnDemoArenaActor* GetArenaActor() const;

	/** 供 Slate HUD 注册“指针是否正悬停在交互面板上”的判定回调，避免穿透冲突 */
	void SetHudPointerHoverQuery(TFunction<bool()> InQuery);

	/** 查询当前绿色框选状态（供 ATcnDemoHud 绘制选框） */
	bool IsMarqueeActive() const { return bLmbDown && bMarqueeDragging; }
	const FVector2D& GetMarqueeStart() const { return MarqueeStart; }
	const FVector2D& GetMarqueeCurrent() const { return MarqueeCurrent; }

	/** 查询当前是否处于 A 键攻击移动等待落点模式 */
	bool IsAttackMoveMode() const { return bAttackMoveMode; }

private:
	bool IsPointerOverHud() const;
	bool DeprojectMouseToBoardPlane(FVector2D& OutWorldXY) const;
	int32 PickUnitUnderCursor(double ExtraScreenRadius = 18.0) const;
	void HandleLeftClick(const FVector2D& MousePos, bool bShiftDown);
	void HandleMarqueeRelease(bool bShiftDown);
	void HandleRightClick();
	void HandleKeyboardShortcuts(float DeltaTime);
	void HandleCameraPanAndZoom(float DeltaTime);

	TWeakObjectPtr<ATcnDemoArenaActor> ArenaActor;
	TFunction<bool()> HudPointerHoverQuery;

	bool bLmbDown = false;
	bool bMarqueeDragging = false;
	FVector2D MarqueeStart = FVector2D::ZeroVector;
	FVector2D MarqueeCurrent = FVector2D::ZeroVector;

	bool bMmbPanning = false;
	FVector2D LastMmbScreenPos = FVector2D::ZeroVector;

	bool bAttackMoveMode = false;
	double LastClickTimeSec = -10.0;
	int32 LastClickedUnitId = INDEX_NONE;
};

#pragma endregion

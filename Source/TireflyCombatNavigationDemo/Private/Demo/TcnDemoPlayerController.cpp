// Copyright Tirefly. All Rights Reserved.

#include "Demo/TcnDemoPlayerController.h"

#include "Demo/TcnDemoArenaActor.h"
#include "Demo/TcnDemoCameraPawn.h"
#include "Demo/TcnDemoCombatRules.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"

ATcnDemoPlayerController::ATcnDemoPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
	DefaultMouseCursor = EMouseCursor::Default;
}

void ATcnDemoPlayerController::BeginPlay()
{
	Super::BeginPlay();

	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	SetShowMouseCursor(true);

	GetArenaActor();
}

void ATcnDemoPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HudPointerHoverQuery = nullptr;
	Super::EndPlay(EndPlayReason);
}

void ATcnDemoPlayerController::BindArenaActor(ATcnDemoArenaActor* InArena)
{
	ArenaActor = InArena;
	if (ATcnDemoArenaActor* Arena = ArenaActor.Get())
	{
		if (ATcnDemoCameraPawn* CamPawn = Cast<ATcnDemoCameraPawn>(GetPawn()))
		{
			CamPawn->ConfigureBoardBounds(Arena->GetBoardCenter(), 1280.0, 1024.0);
			CamPawn->ResetCamera();
		}
	}
}

ATcnDemoArenaActor* ATcnDemoPlayerController::GetArenaActor() const
{
	if (ATcnDemoArenaActor* Cached = ArenaActor.Get())
	{
		return Cached;
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ATcnDemoArenaActor> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

void ATcnDemoPlayerController::SetHudPointerHoverQuery(TFunction<bool()> InQuery)
{
	HudPointerHoverQuery = MoveTemp(InQuery);
}

bool ATcnDemoPlayerController::IsPointerOverHud() const
{
	if (HudPointerHoverQuery && HudPointerHoverQuery())
	{
		return true;
	}
	if (const ATcnDemoArenaActor* Arena = GetArenaActor())
	{
		return Arena->IsPointerOverHud();
	}
	return false;
}

void ATcnDemoPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	if (!ArenaActor.IsValid())
	{
		if (ATcnDemoArenaActor* Found = GetArenaActor())
		{
			BindArenaActor(Found);
		}
	}

	const bool bOverHud = IsPointerOverHud();
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	const bool bHasMouse = GetMousePosition(MouseX, MouseY);
	const FVector2D MousePos(MouseX, MouseY);
	const bool bShiftDown = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);

	// --- 左键点选与绿色框选 ---
	if (WasInputKeyJustPressed(EKeys::LeftMouseButton) && !bOverHud && bHasMouse)
	{
		if (bAttackMoveMode)
		{
			ATcnDemoArenaActor* Arena = GetArenaActor();
			if (Arena)
			{
				const TArray<int32> SelIds = Arena->GetCombatRules().GetSelectedUnitIds();
				if (SelIds.Num() > 0)
				{
					const int32 HitUnitId = PickUnitUnderCursor();
					FVector2D WorldXY = FVector2D::ZeroVector;
					if (HitUnitId != INDEX_NONE)
					{
						Arena->GetCombatRulesMutable().IssueGroupOrder(SelIds, ETcnDemoUnitOrder::AttackTarget, WorldXY, HitUnitId);
					}
					else if (DeprojectMouseToBoardPlane(WorldXY))
					{
						Arena->GetCombatRulesMutable().IssueGroupOrder(SelIds, ETcnDemoUnitOrder::AttackMove, WorldXY, INDEX_NONE);
					}
				}
			}
			bAttackMoveMode = false;
		}
		else
		{
			bLmbDown = true;
			bMarqueeDragging = false;
			MarqueeStart = MousePos;
			MarqueeCurrent = MousePos;
		}
	}
	else if (bLmbDown && IsInputKeyDown(EKeys::LeftMouseButton) && bHasMouse)
	{
		MarqueeCurrent = MousePos;
		if (!bMarqueeDragging && FVector2D::Distance(MarqueeStart, MarqueeCurrent) >= 6.0)
		{
			bMarqueeDragging = true;
		}
	}
	else if (bLmbDown && (!IsInputKeyDown(EKeys::LeftMouseButton) || WasInputKeyJustReleased(EKeys::LeftMouseButton)))
	{
		if (bMarqueeDragging)
		{
			HandleMarqueeRelease(bShiftDown);
		}
		else if (bHasMouse)
		{
			HandleLeftClick(MousePos, bShiftDown);
		}
		bLmbDown = false;
		bMarqueeDragging = false;
	}

	// --- 右键移动 / 集火 / 布阵调位 ---
	if (WasInputKeyJustPressed(EKeys::RightMouseButton) && !bOverHud && bHasMouse)
	{
		if (bAttackMoveMode)
		{
			bAttackMoveMode = false;
		}
		else
		{
			HandleRightClick();
		}
	}

	// --- 键盘快捷键与相机平移/缩放 ---
	HandleKeyboardShortcuts(DeltaTime);
	HandleCameraPanAndZoom(DeltaTime);
}

bool ATcnDemoPlayerController::DeprojectMouseToBoardPlane(FVector2D& OutWorldXY) const
{
	FVector WorldOrigin = FVector::ZeroVector;
	FVector WorldDir = FVector::ZeroVector;
	if (!DeprojectMousePositionToWorld(WorldOrigin, WorldDir))
	{
		return false;
	}
	if (FMath::Abs(WorldDir.Z) < 1e-5)
	{
		return false;
	}
	const ATcnDemoArenaActor* Arena = GetArenaActor();
	const double PlaneZ = Arena ? Arena->GetBoardOrigin().Z : 0.0;
	const double T = (PlaneZ - WorldOrigin.Z) / WorldDir.Z;
	if (T < 0.0)
	{
		return false;
	}
	const FVector Hit = WorldOrigin + WorldDir * T;
	OutWorldXY = FVector2D(Hit.X, Hit.Y);
	return true;
}

int32 ATcnDemoPlayerController::PickUnitUnderCursor(double ExtraScreenRadius) const
{
	const ATcnDemoArenaActor* Arena = GetArenaActor();
	if (!Arena)
	{
		return INDEX_NONE;
	}
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (!GetMousePosition(MouseX, MouseY))
	{
		return INDEX_NONE;
	}
	const FVector2D MousePos(MouseX, MouseY);

	FVector2D PlaneHit = FVector2D::ZeroVector;
	const bool bHasPlaneHit = DeprojectMouseToBoardPlane(PlaneHit);

	int32 BestUnitId = INDEX_NONE;
	double BestScore = TNumericLimits<double>::Max();

	for (const FTcnDemoUnitState& Unit : Arena->GetCombatRules().GetUnits())
	{
		if (!Unit.bAlive)
		{
			continue;
		}
		FVector RenderPos = FVector::ZeroVector;
		if (!Arena->GetUnitRenderLocation(Unit.UnitId, RenderPos))
		{
			continue;
		}

		// 优先检查棋盘平面 2D 碰撞半径命中
		if (bHasPlaneHit)
		{
			const double Dist2D = FVector2D::Distance(PlaneHit, FVector2D(RenderPos.X, RenderPos.Y));
			const double PickRad = Unit.CollisionRadius * 1.25 + 10.0;
			if (Dist2D <= PickRad && Dist2D < BestScore)
			{
				BestScore = Dist2D;
				BestUnitId = Unit.UnitId;
				continue;
			}
		}

		// 屏幕空间辅助拾取（便于点中模型上半身）
		FVector2D ScreenPos = FVector2D::ZeroVector;
		if (ProjectWorldLocationToScreen(RenderPos + FVector(0.0, 0.0, 22.0), ScreenPos, true))
		{
			const double ScreenDist = FVector2D::Distance(MousePos, ScreenPos);
			if (ScreenDist <= ExtraScreenRadius && ScreenDist * 3.0 < BestScore)
			{
				BestScore = ScreenDist * 3.0;
				BestUnitId = Unit.UnitId;
			}
		}
	}

	return BestUnitId;
}

void ATcnDemoPlayerController::HandleLeftClick(const FVector2D& MousePos, bool bShiftDown)
{
	ATcnDemoArenaActor* Arena = GetArenaActor();
	if (!Arena)
	{
		return;
	}

	FTcnDemoCombatRules& Rules = Arena->GetCombatRulesMutable();
	const int32 HitUnitId = PickUnitUnderCursor();
	const double NowSec = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;

	if (HitUnitId == INDEX_NONE)
	{
		if (!bShiftDown)
		{
			Rules.ClearSelection();
		}
		LastClickedUnitId = INDEX_NONE;
		return;
	}

	// 双击同阵营同兵种全选
	if (!bShiftDown && HitUnitId == LastClickedUnitId && (NowSec - LastClickTimeSec) <= 0.35)
	{
		Rules.SelectSameTeamAndArchetype(HitUnitId);
		LastClickedUnitId = INDEX_NONE;
		LastClickTimeSec = -10.0;
		return;
	}

	if (bShiftDown)
	{
		if (const FTcnDemoUnitState* Unit = Rules.FindUnitById(HitUnitId))
		{
			Rules.SetUnitSelected(HitUnitId, !Unit->bSelected);
		}
	}
	else
	{
		Rules.ClearSelection();
		Rules.SetUnitSelected(HitUnitId, true);
	}

	LastClickedUnitId = HitUnitId;
	LastClickTimeSec = NowSec;
}

void ATcnDemoPlayerController::HandleMarqueeRelease(bool bShiftDown)
{
	ATcnDemoArenaActor* Arena = GetArenaActor();
	if (!Arena)
	{
		return;
	}

	FTcnDemoCombatRules& Rules = Arena->GetCombatRulesMutable();
	if (!bShiftDown)
	{
		Rules.ClearSelection();
	}

	const double MinX = FMath::Min(MarqueeStart.X, MarqueeCurrent.X);
	const double MaxX = FMath::Max(MarqueeStart.X, MarqueeCurrent.X);
	const double MinY = FMath::Min(MarqueeStart.Y, MarqueeCurrent.Y);
	const double MaxY = FMath::Max(MarqueeStart.Y, MarqueeCurrent.Y);

	TArray<int32> ToSelect;
	for (const FTcnDemoUnitState& Unit : Rules.GetUnits())
	{
		if (!Unit.bAlive)
		{
			continue;
		}
		FVector RenderPos = FVector::ZeroVector;
		if (!Arena->GetUnitRenderLocation(Unit.UnitId, RenderPos))
		{
			continue;
		}
		FVector2D ScreenPos = FVector2D::ZeroVector;
		if (ProjectWorldLocationToScreen(RenderPos + FVector(0.0, 0.0, 16.0), ScreenPos, true))
		{
			if (ScreenPos.X >= MinX && ScreenPos.X <= MaxX && ScreenPos.Y >= MinY && ScreenPos.Y <= MaxY)
			{
				ToSelect.Add(Unit.UnitId);
			}
		}
	}

	for (int32 UnitId : ToSelect)
	{
		Rules.SetUnitSelected(UnitId, true);
	}
}

void ATcnDemoPlayerController::HandleRightClick()
{
	ATcnDemoArenaActor* Arena = GetArenaActor();
	if (!Arena)
	{
		return;
	}

	FTcnDemoCombatRules& Rules = Arena->GetCombatRulesMutable();
	const TArray<int32> SelIds = Rules.GetSelectedUnitIds();
	if (SelIds.Num() == 0)
	{
		return;
	}

	const int32 HitUnitId = PickUnitUnderCursor();
	if (HitUnitId != INDEX_NONE && Rules.GetSimMode() != ETcnDemoSimMode::Setup)
	{
		const FTcnDemoUnitState* FirstSel = Rules.FindUnitById(SelIds[0]);
		const FTcnDemoUnitState* TargetUnit = Rules.FindUnitById(HitUnitId);
		if (FirstSel && TargetUnit && FirstSel->Team != TargetUnit->Team)
		{
			Rules.IssueGroupOrder(SelIds, ETcnDemoUnitOrder::AttackTarget, FVector2D::ZeroVector, HitUnitId);
			return;
		}
	}

	FVector2D WorldXY = FVector2D::ZeroVector;
	if (DeprojectMouseToBoardPlane(WorldXY))
	{
		Rules.IssueGroupOrder(SelIds, ETcnDemoUnitOrder::Move, WorldXY, INDEX_NONE);
	}
}

void ATcnDemoPlayerController::HandleKeyboardShortcuts(float DeltaTime)
{
	ATcnDemoArenaActor* Arena = GetArenaActor();
	const bool bHasSelection = Arena && (Arena->GetCombatRules().GetSelectedUnitIds().Num() > 0);

	if (WasInputKeyJustPressed(EKeys::Escape))
	{
		if (bAttackMoveMode)
		{
			bAttackMoveMode = false;
		}
		else if (Arena)
		{
			Arena->GetCombatRulesMutable().ClearSelection();
		}
	}

	if (WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		if (ATcnDemoCameraPawn* CamPawn = Cast<ATcnDemoCameraPawn>(GetPawn()))
		{
			CamPawn->ResetCamera();
		}
	}

	if (!Arena)
	{
		return;
	}

	if (bHasSelection)
	{
		if (WasInputKeyJustPressed(EKeys::A))
		{
			bAttackMoveMode = true;
		}
		else if (WasInputKeyJustPressed(EKeys::S))
		{
			bAttackMoveMode = false;
			const TArray<int32> SelIds = Arena->GetCombatRules().GetSelectedUnitIds();
			Arena->GetCombatRulesMutable().IssueGroupOrder(SelIds, ETcnDemoUnitOrder::Stop, FVector2D::ZeroVector, INDEX_NONE);
		}
		else if (WasInputKeyJustPressed(EKeys::H))
		{
			bAttackMoveMode = false;
			const TArray<int32> SelIds = Arena->GetCombatRules().GetSelectedUnitIds();
			Arena->GetCombatRulesMutable().IssueGroupOrder(SelIds, ETcnDemoUnitOrder::Hold, FVector2D::ZeroVector, INDEX_NONE);
		}
		else if (WasInputKeyJustPressed(EKeys::Delete) || WasInputKeyJustPressed(EKeys::BackSpace))
		{
			bAttackMoveMode = false;
			Arena->DeleteSelectedUnits();
		}
	}
}

void ATcnDemoPlayerController::HandleCameraPanAndZoom(float DeltaTime)
{
	ATcnDemoCameraPawn* CamPawn = Cast<ATcnDemoCameraPawn>(GetPawn());
	if (!CamPawn)
	{
		return;
	}

	const ATcnDemoArenaActor* Arena = GetArenaActor();
	const bool bHasSelection = Arena && (Arena->GetCombatRules().GetSelectedUnitIds().Num() > 0);
	const bool bOverHud = IsPointerOverHud();

	// 方向键始终平移；无选区时 WASD 也可平移（有选区时 A/S 优先作为 RTS 攻击移动/停止键）
	double RightInput = 0.0;
	double UpInput = 0.0;
	if (IsInputKeyDown(EKeys::Right) || IsInputKeyDown(EKeys::D)) { RightInput += 1.0; }
	if (IsInputKeyDown(EKeys::Left) || (!bHasSelection && IsInputKeyDown(EKeys::A))) { RightInput -= 1.0; }
	if (IsInputKeyDown(EKeys::Up) || IsInputKeyDown(EKeys::W)) { UpInput += 1.0; }
	if (IsInputKeyDown(EKeys::Down) || (!bHasSelection && IsInputKeyDown(EKeys::S))) { UpInput -= 1.0; }
	CamPawn->PanCameraScreen(RightInput, UpInput, static_cast<double>(DeltaTime));

	// 滚轮缩放（悬停在侧边栏滚动区时不缩放相机）
	if (!bOverHud)
	{
		if (WasInputKeyJustPressed(EKeys::MouseScrollUp))
		{
			CamPawn->ZoomCamera(1.0);
		}
		else if (WasInputKeyJustPressed(EKeys::MouseScrollDown))
		{
			CamPawn->ZoomCamera(-1.0);
		}
	}

	// 中键拖屏
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	const bool bHasMouse = GetMousePosition(MouseX, MouseY);
	const FVector2D MousePos(MouseX, MouseY);
	if (WasInputKeyJustPressed(EKeys::MiddleMouseButton) && !bOverHud && bHasMouse)
	{
		bMmbPanning = true;
		LastMmbScreenPos = MousePos;
	}
	else if (bMmbPanning && IsInputKeyDown(EKeys::MiddleMouseButton) && bHasMouse)
	{
		const FVector2D ScreenDelta = MousePos - LastMmbScreenPos;
		LastMmbScreenPos = MousePos;
		const double DragScale = FMath::Clamp(CamPawn->GetCameraDistance() / 760.0, 0.8, 3.6);
		// 抓屏感：鼠标向右拖，相机向左(-X)；鼠标向下拖，相机向上(-Y)
		CamPawn->PanCameraWorld(FVector2D(-ScreenDelta.X * DragScale, -ScreenDelta.Y * DragScale));
	}
	else if (bMmbPanning && !IsInputKeyDown(EKeys::MiddleMouseButton))
	{
		bMmbPanning = false;
	}
}

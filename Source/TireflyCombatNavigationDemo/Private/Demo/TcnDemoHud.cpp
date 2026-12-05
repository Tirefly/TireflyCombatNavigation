// Copyright Tirefly. All Rights Reserved.

#include "Demo/TcnDemoHud.h"

#include "Demo/TcnDemoArenaActor.h"
#include "Demo/TcnDemoCombatRules.h"
#include "Demo/TcnDemoPlayerController.h"
#include "Engine/Canvas.h"

void ATcnDemoHud::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas)
	{
		return;
	}

	const ATcnDemoPlayerController* DemoPC = Cast<ATcnDemoPlayerController>(PlayerOwner);
	const ATcnDemoArenaActor* Arena = DemoPC ? DemoPC->GetArenaActor() : nullptr;
	if (!Arena)
	{
		return;
	}

	// 1. 绘制所有存活单位头顶血条与法力条
	for (const FTcnDemoUnitState& Unit : Arena->GetCombatRules().GetUnits())
	{
		if (!Unit.bAlive)
		{
			continue;
		}

		FVector WorldPos = FVector::ZeroVector;
		if (!Arena->GetUnitRenderLocation(Unit.UnitId, WorldPos))
		{
			continue;
		}

		const double BarHeightZ = (Unit.Archetype == ETcnDemoArchetype::Tank) ? 68.0 : 56.0;
		const FVector Projected = Project(WorldPos + FVector(0.0, 0.0, BarHeightZ));
		if (Projected.Z <= 0.0)
		{
			continue;
		}

		const float BarW = (Unit.Archetype == ETcnDemoArchetype::Tank) ? 46.0f : 38.0f;
		const float HpH = 4.5f;
		const float ManaH = 3.0f;
		const float Left = static_cast<float>(Projected.X) - BarW * 0.5f;
		const float Top = static_cast<float>(Projected.Y) - 10.0f;

		if (Left + BarW < 0.0f || Left > Canvas->SizeX || Top + 12.0f < 0.0f || Top > Canvas->SizeY)
		{
			continue;
		}

		// 选中单位加一层亮绿外框
		if (Unit.bSelected)
		{
			DrawRect(FLinearColor(0.21f, 1.0f, 0.35f, 0.85f), Left - 2.0f, Top - 2.0f, BarW + 4.0f, HpH + ManaH + 5.0f);
		}

		// 深色底框
		DrawRect(FLinearColor(0.05f, 0.07f, 0.10f, 0.88f), Left - 1.0f, Top - 1.0f, BarW + 2.0f, HpH + ManaH + 3.0f);

		// 血条
		const float HpRatio = static_cast<float>(FMath::Clamp(Unit.Hp / FMath::Max(1.0, Unit.MaxHp), 0.0, 1.0));
		const FLinearColor HpColor = (Unit.Team == ETcnDemoTeam::Blue)
			? FLinearColor(0.18f, 0.62f, 1.0f, 0.96f)
			: FLinearColor(0.95f, 0.28f, 0.25f, 0.96f);
		DrawRect(HpColor, Left, Top, BarW * HpRatio, HpH);

		// 法力条（满蓝时高亮金青色）
		const float ManaRatio = static_cast<float>(FMath::Clamp(Unit.Mana / FMath::Max(1.0, Unit.MaxMana), 0.0, 1.0));
		const FLinearColor ManaColor = (ManaRatio >= 0.99f)
			? FLinearColor(1.0f, 0.86f, 0.28f, 0.98f)
			: FLinearColor(0.24f, 0.84f, 1.0f, 0.92f);
		DrawRect(ManaColor, Left, Top + HpH + 1.0f, BarW * ManaRatio, ManaH);
	}

	// 2. 绘制 RTS 绿色框选矩形
	if (DemoPC && DemoPC->IsMarqueeActive())
	{
		const FVector2D Start = DemoPC->GetMarqueeStart();
		const FVector2D Cur = DemoPC->GetMarqueeCurrent();
		const float X = static_cast<float>(FMath::Min(Start.X, Cur.X));
		const float Y = static_cast<float>(FMath::Min(Start.Y, Cur.Y));
		const float W = static_cast<float>(FMath::Abs(Cur.X - Start.X));
		const float H = static_cast<float>(FMath::Abs(Cur.Y - Start.Y));

		DrawRect(FLinearColor(0.21f, 1.0f, 0.35f, 0.14f), X, Y, W, H);
		const FLinearColor BorderCol(0.21f, 1.0f, 0.35f, 0.94f);
		DrawLine(X, Y, X + W, Y, BorderCol, 1.5f);
		DrawLine(X + W, Y, X + W, Y + H, BorderCol, 1.5f);
		DrawLine(X + W, Y + H, X, Y + H, BorderCol, 1.5f);
		DrawLine(X, Y + H, X, Y, BorderCol, 1.5f);
	}

	// 3. A 键攻击移动模式光标红十字提示
	if (DemoPC && DemoPC->IsAttackMoveMode())
	{
		float MouseX = 0.0f;
		float MouseY = 0.0f;
		if (DemoPC->GetMousePosition(MouseX, MouseY))
		{
			const FLinearColor AttackCol(1.0f, 0.28f, 0.22f, 0.95f);
			DrawLine(MouseX - 10.0f, MouseY, MouseX + 10.0f, MouseY, AttackCol, 2.0f);
			DrawLine(MouseX, MouseY - 10.0f, MouseX, MouseY + 10.0f, AttackCol, 2.0f);
		}
	}
}

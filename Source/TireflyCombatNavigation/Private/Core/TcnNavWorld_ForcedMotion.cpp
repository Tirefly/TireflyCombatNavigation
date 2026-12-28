// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnNavWorld.h"

static FORCEINLINE double TcnFmDist2D(double Ax, double Ay, double Bx, double By)
{
	const double Dx = Bx - Ax;
	const double Dy = By - Ay;
	return FMath::Sqrt(Dx * Dx + Dy * Dy);
}

bool FTcnNavWorld::BeginForcedMotion(FTcnUnitHandle Handle, const FTcnForcedMotionRequest& Request)
{
	FTcnUnitRecord* Unit = FindUnit(Handle);
	if (!Unit || !FMath::IsFinite(Request.DirX) || !FMath::IsFinite(Request.DirY) ||
		!FMath::IsFinite(Request.Distance) || !FMath::IsFinite(Request.Duration) ||
		!FMath::IsFinite(Request.ArcHeight) || !FMath::IsFinite(Request.BehindDistance))
	{
		return false;
	}

	const uint32 UnitIndex = Handle.Index;
	FTcnForcedMotionState Motion;
	Motion.Kind = Request.Kind;
	Motion.StartX = Unit->X;
	Motion.StartY = Unit->Y;
	Motion.Elapsed = 0.0;
	Motion.Duration = FMath::Max(TcnConstants::LogicDt, Request.Duration);
	Motion.ArcHeight = FMath::Max(0.0, Request.ArcHeight);
	Motion.ReferenceTarget = Request.ReferenceTarget;

	if (Request.Kind == ETcnForcedMotionKind::Knockback)
	{
		double DirX = Request.DirX;
		double DirY = Request.DirY;
		const double Len = FMath::Sqrt(DirX * DirX + DirY * DirY);
		if (Len > 1e-6)
		{
			DirX /= Len;
			DirY /= Len;
		}
		else
		{
			DirX = FMath::Cos(Unit->Facing);
			DirY = FMath::Sin(Unit->Facing);
		}
		ComputeKnockbackLanding(UnitIndex, DirX, DirY, FMath::Max(0.0, Request.Distance), Motion.EndX, Motion.EndY);
		StartForcedMotionInternal(UnitIndex, Motion);
		return true;
	}

	if (Request.Kind == ETcnForcedMotionKind::LeapBehind)
	{
		const FTcnUnitRecord* RefTarget = FindUnit(Request.ReferenceTarget);
		if (!RefTarget)
		{
			return false;
		}
		double SpotX = 0.0;
		double SpotY = 0.0;
		if (!FindBehindLandingSpotInternal(UnitIndex, Request.ReferenceTarget.Index, Request.BehindDistance, SpotX, SpotY))
		{
			return false;
		}
		Motion.EndX = SpotX;
		Motion.EndY = SpotY;
		Unit->TargetFacing = FMath::Atan2(SpotY - Unit->Y, SpotX - Unit->X);
		Unit->Facing = Unit->TargetFacing;
		StartForcedMotionInternal(UnitIndex, Motion);
		return true;
	}

	if (Request.Kind == ETcnForcedMotionKind::WallPush)
	{
		const double TargetX = Unit->X + Request.DirX * Request.Distance;
		const double TargetY = Unit->Y + Request.DirY * Request.Distance;
		double SafeX = TargetX;
		double SafeY = TargetY;
		if (!FindNearestFreeLandingPos(UnitIndex, TargetX, TargetY, MAX_uint32, 7, SafeX, SafeY))
		{
			return false;
		}
		Motion.EndX = SafeX;
		Motion.EndY = SafeY;
		StartForcedMotionInternal(UnitIndex, Motion);
		return true;
	}

	return false;
}

bool FTcnNavWorld::QueryBehindLandingSpot(
	FTcnUnitHandle JumperHandle,
	FTcnUnitHandle ReferenceTargetHandle,
	double BehindDistance,
	double& OutX,
	double& OutY) const
{
	if (!FindUnit(JumperHandle) || !FindUnit(ReferenceTargetHandle))
	{
		return false;
	}
	return FindBehindLandingSpotInternal(JumperHandle.Index, ReferenceTargetHandle.Index, BehindDistance, OutX, OutY);
}

bool FTcnNavWorld::FindNearestFreeLandingPos(
	uint32 SelfUnitIndex,
	double TargetX,
	double TargetY,
	uint32 IgnoreUnitIndex,
	int32 MaxRings,
	double& OutX,
	double& OutY) const
{
	const FTcnUnitRecord& Unit = Units[SelfUnitIndex];
	const double CellSize = PathMap.GetCellSize();

	auto IsSpotClear = [this, &Unit, SelfUnitIndex, IgnoreUnitIndex](double Wx, double Wy) -> bool
	{
		if (!PathMap.ContainsCircle(FVector2D(Wx, Wy), Unit.CollisionRadius))
		{
			return false;
		}
		const int32 Gx = PathMap.WorldToGridX(Wx);
		const int32 Gy = PathMap.WorldToGridY(Wy);
		if (PathMap.IsCellStaticBlocked(Gx, Gy))
		{
			return false;
		}
		const double RSafe = Unit.CollisionRadius * 0.45;
		const double Offsets[4][2] = { { -RSafe, 0.0 }, { RSafe, 0.0 }, { 0.0, -RSafe }, { 0.0, RSafe } };
		for (int32 K = 0; K < 4; ++K)
		{
			if (PathMap.IsCellStaticBlocked(
				PathMap.WorldToGridX(Wx + Offsets[K][0]),
				PathMap.WorldToGridY(Wy + Offsets[K][1])))
			{
				return false;
			}
		}

		for (const FReservedLanding& Landing : ReservedLandings)
		{
			const double Required = Landing.Radius + Unit.CollisionRadius;
			if ((Landing.Center - FVector2D(Wx, Wy)).SizeSquared() < FMath::Square(Required - UE_DOUBLE_SMALL_NUMBER))
			{
				return false;
			}
		}

		for (int32 Index = 0; Index < Units.Num(); ++Index)
		{
			const uint32 OtherIdx = static_cast<uint32>(Index);
			if (OtherIdx == SelfUnitIndex || OtherIdx == IgnoreUnitIndex)
			{
				continue;
			}
			const FTcnUnitRecord& Other = Units[Index];
			if (!Other.bActive)
			{
				continue;
			}
			const double MinD = (Unit.CollisionRadius + Other.CollisionRadius) * 0.48;
			// 若对方正在强制位移，检查其已预约的落点而非飞行中的临时坐标，避免同帧抢同一落点
			const double Ox = Other.ForcedMotion.bActive ? Other.ForcedMotion.EndX : Other.X;
			const double Oy = Other.ForcedMotion.bActive ? Other.ForcedMotion.EndY : Other.Y;
			if (TcnFmDist2D(Wx, Wy, Ox, Oy) < MinD)
			{
				return false;
			}
		}
		return true;
	};

	const FVector2D Target = PathMap.ClampCircleCenter(FVector2D(TargetX, TargetY), Unit.CollisionRadius);
	const double Tx = Target.X;
	const double Ty = Target.Y;
	if (IsSpotClear(Tx, Ty))
	{
		OutX = Tx;
		OutY = Ty;
		return true;
	}

	for (int32 Ring = 1; Ring <= MaxRings; ++Ring)
	{
		const double Radius = static_cast<double>(Ring) * CellSize * 0.85;
		const int32 Samples = 8 + Ring * 4;
		for (int32 S = 0; S < Samples; ++S)
		{
			const double Ang = (static_cast<double>(S) / static_cast<double>(Samples)) * UE_DOUBLE_TWO_PI;
			const FVector2D Candidate = PathMap.ClampCircleCenter(
				FVector2D(Tx + FMath::Cos(Ang) * Radius, Ty + FMath::Sin(Ang) * Radius),
				Unit.CollisionRadius);
			if (IsSpotClear(Candidate.X, Candidate.Y))
			{
				OutX = Candidate.X;
				OutY = Candidate.Y;
				return true;
			}
		}
	}
	return false;
}

bool FTcnNavWorld::FindBehindLandingSpotInternal(
	uint32 JumperIndex,
	uint32 ReferenceIndex,
	double BehindDistance,
	double& OutX,
	double& OutY) const
{
	const FTcnUnitRecord& Jumper = Units[JumperIndex];
	const FTcnUnitRecord& Target = Units[ReferenceIndex];

	const double BackBase = Target.Facing + UE_DOUBLE_PI;
	const double IdealDist = (BehindDistance > 0.0)
		? BehindDistance
		: ((Jumper.CollisionRadius + Target.CollisionRadius) * 0.55 + 14.0);
	static constexpr double AngleOffsets[5] = { 0.0, 0.42, -0.42, 0.84, -0.84 };

	for (double Off : AngleOffsets)
	{
		const double Ang = BackBase + Off;
		const double Cx = Target.X + FMath::Cos(Ang) * IdealDist;
		const double Cy = Target.Y + FMath::Sin(Ang) * IdealDist;
		if (!PathMap.ContainsCircle(FVector2D(Cx, Cy), Jumper.CollisionRadius))
		{
			continue;
		}
		const int32 Gx = PathMap.WorldToGridX(Cx);
		const int32 Gy = PathMap.WorldToGridY(Cy);
		if (PathMap.IsCellStaticBlocked(Gx, Gy))
		{
			continue;
		}
		bool bBlocked = false;
		for (int32 Index = 0; Index < Units.Num(); ++Index)
		{
			const uint32 OtherIdx = static_cast<uint32>(Index);
			if (OtherIdx == JumperIndex || OtherIdx == ReferenceIndex)
			{
				continue;
			}
			const FTcnUnitRecord& Other = Units[Index];
			if (!Other.bActive)
			{
				continue;
			}
			const double Ox = Other.ForcedMotion.bActive ? Other.ForcedMotion.EndX : Other.X;
			const double Oy = Other.ForcedMotion.bActive ? Other.ForcedMotion.EndY : Other.Y;
			if (TcnFmDist2D(Cx, Cy, Ox, Oy) < (Jumper.CollisionRadius + Other.CollisionRadius) * 0.48)
			{
				bBlocked = true;
				break;
			}
		}
		if (!bBlocked)
		{
			OutX = Cx;
			OutY = Cy;
			return true;
		}
	}
	return false;
}

void FTcnNavWorld::ComputeKnockbackLanding(
	uint32 UnitIndex,
	double DirX,
	double DirY,
	double Distance,
	double& OutX,
	double& OutY) const
{
	const FTcnUnitRecord& Target = Units[UnitIndex];
	const double Step = TcnConstants::KnockbackRayStep;
	// 射线首先与按碰撞半径内缩的物理外框相交，再按原步长检查沿途障碍。
	if (FMath::Abs(DirX) > UE_DOUBLE_SMALL_NUMBER)
	{
		const double Edge = DirX > 0.0 ? PathMap.GetWorldWidth() - Target.CollisionRadius : Target.CollisionRadius;
		Distance = FMath::Min(Distance, FMath::Max(0.0, (Edge - Target.X) / DirX));
	}
	if (FMath::Abs(DirY) > UE_DOUBLE_SMALL_NUMBER)
	{
		const double Edge = DirY > 0.0 ? PathMap.GetWorldHeight() - Target.CollisionRadius : Target.CollisionRadius;
		Distance = FMath::Min(Distance, FMath::Max(0.0, (Edge - Target.Y) / DirY));
	}
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(Distance / Step));

	double LastValidX = Target.X;
	double LastValidY = Target.Y;
	for (int32 I = 1; I <= Steps; ++I)
	{
		const double D = FMath::Min(Distance, static_cast<double>(I) * Step);
		const double Cx = Target.X + DirX * D;
		const double Cy = Target.Y + DirY * D;
		if (!PathMap.ContainsCircle(FVector2D(Cx, Cy), Target.CollisionRadius))
		{
			break;
		}
		const int32 Gx = PathMap.WorldToGridX(Cx);
		const int32 Gy = PathMap.WorldToGridY(Cy);
		if (PathMap.IsCellStaticBlocked(Gx, Gy))
		{
			break;
		}
		LastValidX = Cx;
		LastValidY = Cy;
	}

	if (!FindNearestFreeLandingPos(UnitIndex, LastValidX, LastValidY, MAX_uint32, 6, OutX, OutY))
	{
		OutX = LastValidX;
		OutY = LastValidY;
	}
}

void FTcnNavWorld::StartForcedMotionInternal(uint32 UnitIndex, const FTcnForcedMotionState& Motion)
{
	FTcnUnitRecord& Unit = Units[UnitIndex];
	// 起飞瞬间释放原位置占位并预约落点占位
	if (Unit.FootprintId != INDEX_NONE)
	{
		PathMap.ReserveUnitFootprintAt(Unit.FootprintId, Motion.EndX, Motion.EndY, Unit.CollisionRadius);
	}

	Unit.Vx = 0.0;
	Unit.Vy = 0.0;
	Unit.SepX = 0.0;
	Unit.SepY = 0.0;
	Unit.YieldFrames = 0;
	Unit.bIsEngagedStationary = false;
	Unit.LocalPath.Reset();
	Unit.LocalPathCost = TNumericLimits<int32>::Max();
	Unit.MacroPath.Reset();
	Unit.bIsBypassing = false;
	Unit.BypassSide = 0;
	Unit.BypassLockFrames = 0;
	Unit.LastObservedBypassSide = 0;
	ClearRetreatReview(Unit);

	Unit.ForcedMotion = Motion;
	Unit.ForcedMotion.bActive = true;
	Unit.ForcedMotion.bReserved = true;
	Unit.StallBlocker.Reset();
	Unit.StuckFrames = 0;
	ReleaseInvalidLandings();
}

void FTcnNavWorld::StepForcedMotion(uint32 UnitIndex)
{
	FTcnUnitRecord& Unit = Units[UnitIndex];
	FTcnForcedMotionState& M = Unit.ForcedMotion;
	if (!M.bActive)
	{
		return;
	}

	M.Elapsed += TcnConstants::LogicDt;
	const double T = FMath::Min(1.0, M.Elapsed / FMath::Max(1e-4, M.Duration));
	const bool bEaseOut = (M.Kind == ETcnForcedMotionKind::Knockback || M.Kind == ETcnForcedMotionKind::WallPush);
	const double Ease = bEaseOut ? (1.0 - (1.0 - T) * (1.0 - T)) : T;

	const FVector2D Center = PathMap.ClampCircleCenter(
		FVector2D(M.StartX + (M.EndX - M.StartX) * Ease, M.StartY + (M.EndY - M.StartY) * Ease),
		Unit.CollisionRadius);
	Unit.X = Center.X;
	Unit.Y = Center.Y;
	const double BaseZ = StaticProvider ? StaticProvider->SampleSurfaceHeightZ(Unit.X, Unit.Y) : Config.BoardOriginZ;
	Unit.Z = BaseZ + 4.0 * M.ArcHeight * T * (1.0 - T);

	if (T >= 1.0)
	{
		const ETcnForcedMotionKind CompletedKind = M.Kind;
		const FTcnUnitHandle RefTarget = M.ReferenceTarget;
		Unit.Z = BaseZ;
		M = FTcnForcedMotionState{};

		double FinalX = Unit.X;
		double FinalY = Unit.Y;
		if (FindNearestFreeLandingPos(UnitIndex, Unit.X, Unit.Y, MAX_uint32, 6, FinalX, FinalY))
		{
			if (TcnFmDist2D(FinalX, FinalY, Unit.X, Unit.Y) > 1.0)
			{
				++Diagnostics.LandingAdjustmentCount;
			}
			Unit.X = FinalX;
			Unit.Y = FinalY;
			Unit.Z = StaticProvider ? StaticProvider->SampleSurfaceHeightZ(Unit.X, Unit.Y) : Config.BoardOriginZ;
		}

		if (Unit.FootprintId != INDEX_NONE)
		{
			PathMap.ReserveUnitFootprintAt(Unit.FootprintId, Unit.X, Unit.Y, Unit.CollisionRadius);
		}
		Unit.ResetRecentCells();
		Unit.LastCellIdx = GetCellIdx(Unit.X, Unit.Y);

		if (CompletedKind == ETcnForcedMotionKind::LeapBehind && RefTarget.IsValid())
		{
			if (const FTcnUnitRecord* Target = FindUnit(RefTarget))
			{
				SetUnitTarget(MakeHandle(UnitIndex), RefTarget);
				Unit.TargetFacing = FMath::Atan2(Target->Y - Unit.Y, Target->X - Unit.X);
				Unit.Facing = Unit.TargetFacing;
			}
		}

		FTcnKernelForcedMotionEvent CompleteEvent;
		CompleteEvent.UnitHandle = MakeHandle(UnitIndex);
		CompleteEvent.Kind = CompletedKind;
		CompleteEvent.LocalX = Unit.X;
		CompleteEvent.LocalY = Unit.Y;
		CompleteEvent.SurfaceZ = Unit.Z;
		PendingForcedMotionEvents.Add(CompleteEvent);
	}
}

// Copyright Tirefly. All Rights Reserved.

#include "Tests/TcnBenchmarkHarness.h"
#include "Core/TcnNavWorld.h"
#include "StaticProvider/TcnGridNavProvider.h"
#include "Types/TcnConstants.h"

namespace
{
	struct FTcnBenchRng
	{
		uint32 State = TcnConstants::DefaultRngSeed;

		uint32 NextU32()
		{
			uint32 X = State;
			X ^= (X << 13);
			X ^= (X >> 17);
			X ^= (X << 5);
			State = (X != 0u) ? X : 1u;
			return State;
		}

		int32 NextInt(int32 ExclusiveMax)
		{
			return (ExclusiveMax > 0) ? static_cast<int32>(NextU32() % static_cast<uint32>(ExclusiveMax)) : 0;
		}
	};

	struct FTcnBenchUnit
	{
		FTcnUnitHandle Handle;
		int32 Team = 0;
		ETcnBenchmarkArchetype Archetype = ETcnBenchmarkArchetype::Melee;
		bool bAlive = true;
		bool bIsMidOrBackRow = false;
		bool bIsRanged = false;
		double Hp = 420.0;
		double Mana = 0.0;
		double Damage = 42.0;
		double AttackSpeed = 1.15;
		double AttackCooldown = 0.0;
		double Range = 95.0;
		double Acquire = 600.0;
		double CollisionRadius = 31.0;
		double ProjectileSpeed = 0.0;
		int32 TargetIndex = INDEX_NONE;
	};

	struct FTcnBenchProjectile
	{
		int32 SourceIndex = INDEX_NONE;
		int32 TargetIndex = INDEX_NONE;
		double X = 0.0;
		double Y = 0.0;
		double TargetX = 0.0;
		double TargetY = 0.0;
		double Damage = 34.0;
		double Speed = 980.0;
	};

	double NormalizeAngleRad(double Angle)
	{
		while (Angle > UE_DOUBLE_PI)
		{
			Angle -= UE_DOUBLE_TWO_PI;
		}
		while (Angle < -UE_DOUBLE_PI)
		{
			Angle += UE_DOUBLE_TWO_PI;
		}
		return Angle;
	}

	double Dist2D(double Ax, double Ay, double Bx, double By)
	{
		const double Dx = Bx - Ax;
		const double Dy = By - Ay;
		return FMath::Sqrt(Dx * Dx + Dy * Dy);
	}

	void FillArchetypeParams(ETcnBenchmarkArchetype Arch, FTcnUnitSpawnParams& OutSpawn, FTcnBenchUnit& OutBench)
	{
		switch (Arch)
		{
		case ETcnBenchmarkArchetype::Tank:
			OutSpawn.CollisionRadius = 48.0;
			OutSpawn.MoveSpeed = 245.0;
			OutSpawn.EngageRange = 100.0;
			OutSpawn.TurnRate = 0.5;
			OutSpawn.Priority = 6;
			OutSpawn.TurnTier = 5;
			OutSpawn.SepTier = 1;
			OutBench.Hp = 850.0;
			OutBench.Damage = 28.0;
			OutBench.AttackSpeed = 0.75;
			OutBench.Range = 100.0;
			OutBench.Acquire = 550.0;
			OutBench.CollisionRadius = 48.0;
			OutBench.bIsRanged = false;
			OutBench.ProjectileSpeed = 0.0;
			break;
		case ETcnBenchmarkArchetype::Ranged:
			OutSpawn.CollisionRadius = 32.0;
			OutSpawn.MoveSpeed = 270.0;
			OutSpawn.EngageRange = 420.0;
			OutSpawn.TurnRate = 0.6;
			OutSpawn.Priority = 2;
			OutSpawn.TurnTier = 0;
			OutSpawn.SepTier = 1;
			OutBench.Hp = 310.0;
			OutBench.Damage = 34.0;
			OutBench.AttackSpeed = 1.05;
			OutBench.Range = 420.0;
			OutBench.Acquire = 680.0;
			OutBench.CollisionRadius = 32.0;
			OutBench.bIsRanged = true;
			OutBench.ProjectileSpeed = 980.0;
			break;
		case ETcnBenchmarkArchetype::Melee:
		default:
			OutSpawn.CollisionRadius = 31.0;
			OutSpawn.MoveSpeed = 285.0;
			OutSpawn.EngageRange = 95.0;
			OutSpawn.TurnRate = 0.6;
			OutSpawn.Priority = 3;
			OutSpawn.TurnTier = 6;
			OutSpawn.SepTier = 2;
			OutBench.Hp = 420.0;
			OutBench.Damage = 42.0;
			OutBench.AttackSpeed = 1.15;
			OutBench.Range = 95.0;
			OutBench.Acquire = 600.0;
			OutBench.CollisionRadius = 31.0;
			OutBench.bIsRanged = false;
			OutBench.ProjectileSpeed = 0.0;
			break;
		}
	}
}

FTcnBenchmarkResult FTcnBenchmarkHarness::RunScenario(const FTcnBenchmarkScenarioDef& Scenario, int32 TargetFrames)
{
	FTcnBenchmarkResult Result;
	Result.ScenarioId = Scenario.Id;

	FTcnGridNavProvider GridProvider(
		TcnConstants::DefaultGridWidth,
		TcnConstants::DefaultGridHeight,
		TcnConstants::DefaultCellSize,
		0.0);
	for (const FTcnBenchmarkObstacleRect& Obs : Scenario.Obstacles)
	{
		for (int32 Gy = Obs.MinY; Gy <= Obs.MaxY; ++Gy)
		{
			for (int32 Gx = Obs.MinX; Gx <= Obs.MaxX; ++Gx)
			{
				GridProvider.SetStaticBlockedCell(Gx, Gy, true);
			}
		}
	}

	FTcnWorldConfig Config;
	Config.CellSize = TcnConstants::DefaultCellSize;
	Config.GridWidth = TcnConstants::DefaultGridWidth;
	Config.GridHeight = TcnConstants::DefaultGridHeight;
	Config.BoardOriginZ = 0.0;
	Config.RngSeed = static_cast<int32>(TcnConstants::DefaultRngSeed);

	FTcnNavWorld World;
	World.Initialize(Config, &GridProvider);

	TArray<FTcnBenchUnit> BenchUnits;
	BenchUnits.Reserve(Scenario.Units.Num());
	TArray<FTcnUnitHandle> BlueHandles;
	TArray<FTcnUnitHandle> RedHandles;
	double BlueSumX = 0.0;
	double BlueSumY = 0.0;
	double RedSumX = 0.0;
	double RedSumY = 0.0;

	for (const FTcnBenchmarkUnitSpawn& Spawn : Scenario.Units)
	{
		FTcnUnitSpawnParams NavSpawn;
		NavSpawn.X = Spawn.X;
		NavSpawn.Y = Spawn.Y;
		NavSpawn.Facing = (Spawn.Team == 0) ? 0.0 : UE_DOUBLE_PI;
		NavSpawn.CooperationGroupId = (Spawn.Team == 0) ? 1 : 2;

		FTcnBenchUnit BenchUnit;
		BenchUnit.Team = Spawn.Team;
		BenchUnit.Archetype = Spawn.Archetype;
		BenchUnit.bIsMidOrBackRow = Spawn.bIsMidOrBackRow;
		FillArchetypeParams(Spawn.Archetype, NavSpawn, BenchUnit);

		BenchUnit.Handle = World.RegisterUnit(NavSpawn);
		BenchUnits.Add(BenchUnit);

		if (Spawn.Team == 0)
		{
			BlueHandles.Add(BenchUnit.Handle);
			BlueSumX += Spawn.X;
			BlueSumY += Spawn.Y;
		}
		else
		{
			RedHandles.Add(BenchUnit.Handle);
			RedSumX += Spawn.X;
			RedSumY += Spawn.Y;
		}
	}

	if (BlueHandles.Num() > 0 && RedHandles.Num() > 0)
	{
		FTcnGroupOrderParams BlueOrder;
		BlueOrder.Units = BlueHandles;
		BlueOrder.GoalX = RedSumX / static_cast<double>(RedHandles.Num());
		BlueOrder.GoalY = RedSumY / static_cast<double>(RedHandles.Num());
		BlueOrder.bPrewriteInitialVelocity = true;
		World.IssueGroupOrder(BlueOrder);

		FTcnGroupOrderParams RedOrder;
		RedOrder.Units = RedHandles;
		RedOrder.GoalX = BlueSumX / static_cast<double>(BlueHandles.Num());
		RedOrder.GoalY = BlueSumY / static_cast<double>(BlueHandles.Num());
		RedOrder.bPrewriteInitialVelocity = true;
		World.IssueGroupOrder(RedOrder);
	}

	FTcnBenchRng HostRng;
	TArray<FTcnBenchProjectile> Projectiles;
	TArray<FTcnUnitHandle> CandidateScratch;
	TArray<FTcnUnitNavSnapshot> Snapshots;
	Snapshots.SetNum(BenchUnits.Num());

	auto FindIndexByHandle = [&BenchUnits](FTcnUnitHandle Handle) -> int32
	{
		if (!Handle.IsValid())
		{
			return INDEX_NONE;
		}
		for (int32 Idx = 0; Idx < BenchUnits.Num(); ++Idx)
		{
			if (BenchUnits[Idx].bAlive && BenchUnits[Idx].Handle == Handle)
			{
				return Idx;
			}
		}
		return INDEX_NONE;
	};

	auto ApplyDamage = [&BenchUnits, &World](int32 TargetIdx, double Dmg)
	{
		if (!BenchUnits.IsValidIndex(TargetIdx) || !BenchUnits[TargetIdx].bAlive)
		{
			return;
		}
		BenchUnits[TargetIdx].Hp -= Dmg;
		if (BenchUnits[TargetIdx].Hp <= 0.0)
		{
			BenchUnits[TargetIdx].Hp = 0.0;
			BenchUnits[TargetIdx].bAlive = false;
			World.UnregisterUnit(BenchUnits[TargetIdx].Handle);
		}
	};

	const double WorldW = static_cast<double>(Config.GridWidth) * Config.CellSize;
	const double WorldH = static_cast<double>(Config.GridHeight) * Config.CellSize;

	for (int32 Frame = 1; Frame <= TargetFrames; ++Frame)
	{
		// 同步当前快照用于宿主索敌、攻击与技能判定
		for (int32 I = 0; I < BenchUnits.Num(); ++I)
		{
			if (BenchUnits[I].bAlive)
			{
				World.GetUnitSnapshot(BenchUnits[I].Handle, Snapshots[I]);
			}
		}

		for (int32 I = 0; I < BenchUnits.Num(); ++I)
		{
			FTcnBenchUnit& U = BenchUnits[I];
			if (!U.bAlive)
			{
				continue;
			}
			if (U.AttackCooldown > 0.0)
			{
				U.AttackCooldown = FMath::Max(0.0, U.AttackCooldown - TcnConstants::LogicDt);
			}
			FTcnUnitNavSnapshot Snap;
			if (!World.GetUnitSnapshot(U.Handle, Snap) || Snap.bInForcedMotion)
			{
				continue;
			}
			Snapshots[I] = Snap;

			// 清理已死亡目标
			if (U.TargetIndex != INDEX_NONE && !BenchUnits[U.TargetIndex].bAlive)
			{
				U.TargetIndex = INDEX_NONE;
			}

			// 满蓝技能释放（仅测试夹具驱动，测试内核动态墙/击退/跳背全链路）
			if (U.Mana >= 100.0)
			{
				bool bCasted = false;
				if (U.Archetype == ETcnBenchmarkArchetype::Ranged)
				{
					int32 SkillTargetIdx = U.TargetIndex;
					if (SkillTargetIdx == INDEX_NONE)
					{
						double BestScore = TNumericLimits<double>::Max();
						for (int32 J = 0; J < BenchUnits.Num(); ++J)
						{
							if (!BenchUnits[J].bAlive || BenchUnits[J].Team == U.Team)
							{
								continue;
							}
							const double D = Dist2D(Snap.X, Snap.Y, Snapshots[J].X, Snapshots[J].Y);
							if (D < BestScore)
							{
								BestScore = D;
								SkillTargetIdx = J;
							}
						}
					}
					if (SkillTargetIdx != INDEX_NONE)
					{
						const double Ang = FMath::Atan2(Snapshots[SkillTargetIdx].Y - Snap.Y, Snapshots[SkillTargetIdx].X - Snap.X);
						const double DistAhead = U.Range * 0.5;
						FTcnDynamicWallParams WallParams;
						WallParams.CenterX = FMath::Clamp(Snap.X + FMath::Cos(Ang) * DistAhead, 96.0, WorldW - 96.0);
						WallParams.CenterY = FMath::Clamp(Snap.Y + FMath::Sin(Ang) * DistAhead, 96.0, WorldH - 96.0);
						WallParams.NormalX = FMath::Cos(Ang);
						WallParams.NormalY = FMath::Sin(Ang);
						WallParams.HalfLength = 100.0;
						WallParams.HalfThickness = 25.0;
						WallParams.Duration = 8.0;
						WallParams.CooperationGroupId = (U.Team == 0) ? 1 : 2;
						if (World.AddDynamicWall(WallParams).IsValid())
						{
							U.Mana = 0.0;
							++Result.SkillCasts;
							bCasted = true;
						}
					}
				}
				else if (U.Archetype == ETcnBenchmarkArchetype::Tank)
				{
					const double ConeRange = 160.0;
					const double CosHalf = FMath::Cos(UE_DOUBLE_PI / 3.0);
					const double FwdX = FMath::Cos(Snap.Facing);
					const double FwdY = FMath::Sin(Snap.Facing);
					TArray<int32> HitIndices;
					for (int32 J = 0; J < BenchUnits.Num(); ++J)
					{
						if (!BenchUnits[J].bAlive || BenchUnits[J].Team == U.Team)
						{
							continue;
						}
						FTcnUnitNavSnapshot TargetSnap;
						if (!World.GetUnitSnapshot(BenchUnits[J].Handle, TargetSnap) || TargetSnap.bInForcedMotion)
						{
							continue;
						}
						Snapshots[J] = TargetSnap;
						const double Dx = TargetSnap.X - Snap.X;
						const double Dy = TargetSnap.Y - Snap.Y;
						const double D = FMath::Sqrt(Dx * Dx + Dy * Dy);
						if (D > ConeRange + (U.CollisionRadius + BenchUnits[J].CollisionRadius) * 0.5)
						{
							continue;
						}
						const double Dot = (D > 1e-3) ? ((Dx / D) * FwdX + (Dy / D) * FwdY) : 1.0;
						if (Dot >= CosHalf)
						{
							HitIndices.Add(J);
						}
					}
					if (HitIndices.Num() > 0)
					{
						U.Mana = 0.0;
						++Result.SkillCasts;
						bCasted = true;
						for (int32 J : HitIndices)
						{
							const double Dx = Snapshots[J].X - Snap.X;
							const double Dy = Snapshots[J].Y - Snap.Y;
							const double D = FMath::Sqrt(Dx * Dx + Dy * Dy);
							FTcnForcedMotionRequest Req;
							Req.Kind = ETcnForcedMotionKind::Knockback;
							Req.DirX = (D > 1e-3) ? (Dx / D) : FwdX;
							Req.DirY = (D > 1e-3) ? (Dy / D) : FwdY;
							Req.Distance = 300.0;
							Req.Duration = 0.32;
							Req.ArcHeight = 28.0;
							World.BeginForcedMotion(BenchUnits[J].Handle, Req);
						}
					}
				}
				else if (U.Archetype == ETcnBenchmarkArchetype::Melee)
				{
					TArray<int32> FarCands;
					int32 BestFallbackIdx = INDEX_NONE;
					double BestFallbackDist = -1.0;
					for (int32 J = 0; J < BenchUnits.Num(); ++J)
					{
						if (!BenchUnits[J].bAlive || BenchUnits[J].Team == U.Team)
						{
							continue;
						}
						FTcnUnitNavSnapshot TargetSnap;
						if (!World.GetUnitSnapshot(BenchUnits[J].Handle, TargetSnap) || TargetSnap.bInForcedMotion)
						{
							continue;
						}
						Snapshots[J] = TargetSnap;
						double OutX = 0.0;
						double OutY = 0.0;
						if (!World.QueryBehindLandingSpot(U.Handle, BenchUnits[J].Handle, 0.0, OutX, OutY))
						{
							continue;
						}
						const double D = Dist2D(Snap.X, Snap.Y, Snapshots[J].X, Snapshots[J].Y);
						if (D > 500.0)
						{
							FarCands.Add(J);
						}
						else if (D > BestFallbackDist)
						{
							BestFallbackDist = D;
							BestFallbackIdx = J;
						}
					}
					int32 ChosenIdx = INDEX_NONE;
					if (FarCands.Num() > 0)
					{
						ChosenIdx = FarCands[HostRng.NextInt(FarCands.Num())];
					}
					else
					{
						ChosenIdx = BestFallbackIdx;
					}
					if (ChosenIdx != INDEX_NONE)
					{
						const double D = Dist2D(Snap.X, Snap.Y, Snapshots[ChosenIdx].X, Snapshots[ChosenIdx].Y);
						FTcnForcedMotionRequest Req;
						Req.Kind = ETcnForcedMotionKind::LeapBehind;
						Req.ReferenceTarget = BenchUnits[ChosenIdx].Handle;
						Req.BehindDistance = 0.0;
						Req.Duration = 0.38;
						Req.ArcHeight = FMath::Min(180.0, 65.0 + D * 0.14);
						if (World.BeginForcedMotion(U.Handle, Req))
						{
							U.Mana = 0.0;
							U.TargetIndex = ChosenIdx;
							++Result.SkillCasts;
							bCasted = true;
						}
					}
				}
				if (bCasted)
				{
					continue;
				}
			}

			// 初始索敌或通过内核策略反转几何仲裁换敌
			if (U.TargetIndex == INDEX_NONE)
			{
				int32 BestIdx = INDEX_NONE;
				double BestScore = TNumericLimits<double>::Max();
				const double SearchRange = FMath::Max(U.Acquire, 2600.0);
				for (int32 J = 0; J < BenchUnits.Num(); ++J)
				{
					if (!BenchUnits[J].bAlive || BenchUnits[J].Team == U.Team)
					{
						continue;
					}
					const double D = Dist2D(Snap.X, Snap.Y, Snapshots[J].X, Snapshots[J].Y);
					if (D > SearchRange)
					{
						continue;
					}
					const double Score = D - (BenchUnits[J].Archetype == ETcnBenchmarkArchetype::Tank ? 12.0 : 0.0);
					if (Score < BestScore)
					{
						BestScore = Score;
						BestIdx = J;
					}
				}
				if (BestIdx != INDEX_NONE)
				{
					U.TargetIndex = BestIdx;
					World.SetUnitTarget(U.Handle, BenchUnits[BestIdx].Handle);
				}
			}
			else if (!World.IsUnitInEngageRange(U.Handle, BenchUnits[U.TargetIndex].Handle))
			{
				CandidateScratch.Reset();
				for (int32 J = 0; J < BenchUnits.Num(); ++J)
				{
					if (BenchUnits[J].bAlive && BenchUnits[J].Team != U.Team)
					{
						CandidateScratch.Add(BenchUnits[J].Handle);
					}
				}
				FTcnRetargetRequest RetargetReq;
				RetargetReq.SelfHandle = U.Handle;
				RetargetReq.CandidateHandles = CandidateScratch;
				RetargetReq.EngageRange = U.Range;
				RetargetReq.AcquireRange = U.Acquire;
				const FTcnRetargetResult RetargetRes = World.EvaluateRetargetCandidates(RetargetReq);
				if (RetargetRes.bChanged && RetargetRes.SelectedHandle.IsValid())
				{
					const int32 NewIdx = FindIndexByHandle(RetargetRes.SelectedHandle);
					if (NewIdx != INDEX_NONE)
					{
						U.TargetIndex = NewIdx;
					}
				}
			}

			// 射程内普攻判定
			if (U.TargetIndex != INDEX_NONE && BenchUnits[U.TargetIndex].bAlive)
			{
				if (World.IsUnitInEngageRange(U.Handle, BenchUnits[U.TargetIndex].Handle))
				{
					const double TargetFacing = FMath::Atan2(
						Snapshots[U.TargetIndex].Y - Snap.Y,
						Snapshots[U.TargetIndex].X - Snap.X);
					const double AngleDiff = FMath::Abs(NormalizeAngleRad(TargetFacing - Snap.Facing));
					if (U.AttackCooldown <= 0.0 && AngleDiff <= 0.65)
					{
						U.AttackCooldown = 1.0 / U.AttackSpeed;
						if (U.bIsRanged)
						{
							Projectiles.Add(FTcnBenchProjectile{
								I,
								U.TargetIndex,
								Snap.X,
								Snap.Y,
								Snapshots[U.TargetIndex].X,
								Snapshots[U.TargetIndex].Y,
								U.Damage,
								U.ProjectileSpeed
							});
						}
						else
						{
							ApplyDamage(U.TargetIndex, U.Damage);
							U.Mana = FMath::Min(100.0, U.Mana + 10.0);
						}
					}
				}
			}
		}

		// 推进内核 30Hz 固定逻辑帧
		World.StepFixedFrame();
		Result.FramesExecuted = Frame;

		// 第 1 帧检查中后排误绕计数（对应 dense32v32 冲阵红线）
		if (Frame == 1)
		{
			for (int32 I = 0; I < BenchUnits.Num(); ++I)
			{
				if (!BenchUnits[I].bAlive || !BenchUnits[I].bIsMidOrBackRow)
				{
					continue;
				}
				FTcnUnitNavSnapshot AfterSnap;
				if (World.GetUnitSnapshot(BenchUnits[I].Handle, AfterSnap) && AfterSnap.bIsBypassing)
				{
					++Result.Frame1MidRowFalseBypassCount;
				}
			}
		}

		// 推进远程弹道
		for (int32 PIdx = Projectiles.Num() - 1; PIdx >= 0; --PIdx)
		{
			FTcnBenchProjectile& P = Projectiles[PIdx];
			if (BenchUnits.IsValidIndex(P.TargetIndex) && BenchUnits[P.TargetIndex].bAlive)
			{
				FTcnUnitNavSnapshot TgtSnap;
				if (World.GetUnitSnapshot(BenchUnits[P.TargetIndex].Handle, TgtSnap))
				{
					P.TargetX = TgtSnap.X;
					P.TargetY = TgtSnap.Y;
				}
			}
			const double Dx = P.TargetX - P.X;
			const double Dy = P.TargetY - P.Y;
			const double D = FMath::Sqrt(Dx * Dx + Dy * Dy);
			const double Step = P.Speed * TcnConstants::LogicDt;
			if (D <= Step + 12.0)
			{
				if (BenchUnits.IsValidIndex(P.TargetIndex) && BenchUnits[P.TargetIndex].bAlive)
				{
					ApplyDamage(P.TargetIndex, P.Damage);
					if (BenchUnits.IsValidIndex(P.SourceIndex) && BenchUnits[P.SourceIndex].bAlive)
					{
						BenchUnits[P.SourceIndex].Mana = FMath::Min(100.0, BenchUnits[P.SourceIndex].Mana + 10.0);
					}
				}
				Projectiles.RemoveAtSwap(PIdx, 1, EAllowShrinking::No);
			}
			else
			{
				P.X += (Dx / D) * Step;
				P.Y += (Dy / D) * Step;
			}
		}

		const FTcnWorldDiagnostics& Diag = World.GetDiagnostics();
		Result.MaxGhostFootprintCount = FMath::Max(Result.MaxGhostFootprintCount, Diag.GhostFootprintCount);

		int32 BlueAliveCount = 0;
		int32 RedAliveCount = 0;
		for (const FTcnBenchUnit& U : BenchUnits)
		{
			if (!U.bAlive)
			{
				continue;
			}
			if (U.Team == 0)
			{
				++BlueAliveCount;
			}
			else
			{
				++RedAliveCount;
			}
		}
		Result.BlueAlive = BlueAliveCount;
		Result.RedAlive = RedAliveCount;
		if (BlueAliveCount == 0 || RedAliveCount == 0)
		{
			Result.bFinishedEarly = (Frame < TargetFrames);
			// 继续空跑至满 3600 帧以验证残局静止、动态墙到期回收与零幽灵占位
		}
	}

	const FTcnWorldDiagnostics& FinalDiag = World.GetDiagnostics();
	Result.WallOverlapCount = FinalDiag.WallOverlapCount;
	Result.NaNErrorCount = FinalDiag.NaNErrorCount;
	Result.LandingAdjustmentCount = FinalDiag.LandingAdjustmentCount;
	Result.BypassSideFlipCount = FinalDiag.BypassSideFlipCount;
	Result.RetreatReviewTriggers = FinalDiag.RetreatReviewTriggers;
	Result.EscapeRetargetTriggers = FinalDiag.EscapeRetargetTriggers;
	Result.LocalAStarCalls = FinalDiag.LocalAStarCalls;
	Result.MacroAStarCalls = FinalDiag.MacroAStarCalls;
	return Result;
}

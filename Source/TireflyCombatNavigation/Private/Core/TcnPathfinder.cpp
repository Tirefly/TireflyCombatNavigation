// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnPathfinder.h"

struct FTcnDir8Spec
{
	int32 Dx;
	int32 Dy;
	int32 Cost;
	uint8 Mask;
	bool bDiag;
};

static constexpr FTcnDir8Spec TcnPfDirs8[8] =
{
	{ -1, -1, TcnConstants::CostDiagonal,   0x83u, true  }, // NW
	{  0, -1, TcnConstants::CostOrthogonal, 0x02u, false }, // N
	{  1, -1, TcnConstants::CostDiagonal,   0x0Eu, true  }, // NE
	{  1,  0, TcnConstants::CostOrthogonal, 0x08u, false }, // E
	{  1,  1, TcnConstants::CostDiagonal,   0x38u, true  }, // SE
	{  0,  1, TcnConstants::CostOrthogonal, 0x20u, false }, // S
	{ -1,  1, TcnConstants::CostDiagonal,   0xE0u, true  }, // SW
	{ -1,  0, TcnConstants::CostOrthogonal, 0x80u, false }, // W
};

static FORCEINLINE int32 TcnPfOctileHeuristic(int32 Dx, int32 Dy)
{
	const int32 Adx = (Dx < 0) ? -Dx : Dx;
	const int32 Ady = (Dy < 0) ? -Dy : Dy;
	const int32 Diag = (Adx < Ady) ? Adx : Ady;
	const int32 Straight = Adx + Ady - 2 * Diag;
	return Diag * TcnConstants::CostDiagonal + Straight * TcnConstants::CostOrthogonal;
}

static FORCEINLINE bool TcnPfContainsRecentCell(const int32* RecentCells, int32 Count, int32 CellIdx)
{
	if (!RecentCells || Count <= 0)
	{
		return false;
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (RecentCells[Index] == CellIdx)
		{
			return true;
		}
	}
	return false;
}

void FTcnPathfinder::Initialize(FTcnPathMap* InPathMap)
{
	PathMap = InPathMap;
	FrameLocalBudgetUsed = 0;
	SearchStamp = 1;

	if (!PathMap)
	{
		return;
	}

	const int32 Total = PathMap->GetSize();
	GScore.Init(0, Total);
	Parent.Init(-1, Total);
	ClosedStamp.Init(0, Total);
	OpenStamp.Init(0, Total);
	LocalHeap.Reserve(256);

	const int32 MacroTotal = PathMap->GetPyramidWidth(0) * PathMap->GetPyramidHeight(0);
	MacroGScore.Init(0x3fffffff, MacroTotal);
	MacroParent.Init(-1, MacroTotal);
	MacroClosed.Init(0u, MacroTotal);
	MacroHeap.Reserve(256);
}

void FTcnPathfinder::ResetFrameBudget()
{
	FrameLocalBudgetUsed = 0;
}

bool FTcnPathfinder::HasLocalBudget() const
{
	return FrameLocalBudgetUsed < FrameLocalBudgetCap;
}

void FTcnPathfinder::HeapClear(TArray<FHeapNode>& Heap)
{
	Heap.Reset();
}

void FTcnPathfinder::HeapPush(TArray<FHeapNode>& Heap, const FHeapNode& Node)
{
	Heap.Add(Node);
	int32 Index = Heap.Num() - 1;
	while (Index > 0)
	{
		const int32 ParentIdx = (Index - 1) >> 1;
		if (Heap[ParentIdx].F <= Heap[Index].F)
		{
			break;
		}
		Swap(Heap[ParentIdx], Heap[Index]);
		Index = ParentIdx;
	}
}

FTcnPathfinder::FHeapNode FTcnPathfinder::HeapPop(TArray<FHeapNode>& Heap)
{
	const FHeapNode Top = Heap[0];
	const FHeapNode Last = Heap.Pop(EAllowShrinking::No);
	if (Heap.Num() > 0)
	{
		Heap[0] = Last;
		int32 Index = 0;
		const int32 Count = Heap.Num();
		while (true)
		{
			const int32 Left = (Index << 1) + 1;
			const int32 Right = Left + 1;
			int32 MinIdx = Index;
			if (Left < Count && Heap[Left].F < Heap[MinIdx].F)
			{
				MinIdx = Left;
			}
			if (Right < Count && Heap[Right].F < Heap[MinIdx].F)
			{
				MinIdx = Right;
			}
			if (MinIdx == Index)
			{
				break;
			}
			Swap(Heap[MinIdx], Heap[Index]);
			Index = MinIdx;
		}
	}
	return Top;
}

void FTcnPathfinder::SimplifyMacroWaypoints(TArray<FTcnWaypoint2D>& InOutPoints) const
{
	if (InOutPoints.Num() <= 2)
	{
		return;
	}

	TArray<FTcnWaypoint2D> Simplified;
	Simplified.Reserve(InOutPoints.Num());
	Simplified.Add(InOutPoints[0]);

	for (int32 Index = 1; Index < InOutPoints.Num() - 1; ++Index)
	{
		const FTcnWaypoint2D& Prev = Simplified.Last();
		const FTcnWaypoint2D& Curr = InOutPoints[Index];
		const FTcnWaypoint2D& Next = InOutPoints[Index + 1];
		const double V1x = Curr.X - Prev.X;
		const double V1y = Curr.Y - Prev.Y;
		const double V2x = Next.X - Curr.X;
		const double V2y = Next.Y - Curr.Y;
		const double Cross = FMath::Abs(V1x * V2y - V1y * V2x);
		if (Cross > 1e-2)
		{
			Simplified.Add(Curr);
		}
	}

	Simplified.Add(InOutPoints.Last());
	InOutPoints = MoveTemp(Simplified);
}

void FTcnPathfinder::FindMacroPath(
	double StartWx,
	double StartWy,
	double GoalWx,
	double GoalWy,
	TArray<FTcnWaypoint2D>& OutWaypoints)
{
	OutWaypoints.Reset();
	if (!PathMap || !PathMap->HasAnyStaticBlockers())
	{
		OutWaypoints.Add(FTcnWaypoint2D{ GoalWx, GoalWy, INDEX_NONE });
		return;
	}

	const int32 W = PathMap->GetPyramidWidth(0);
	const int32 H = PathMap->GetPyramidHeight(0);
	const TArray<uint8>& L0 = PathMap->GetPyramidLayer(0);
	const double CellSize = PathMap->GetCellSize();

	const int32 Sx = FMath::Clamp(PathMap->WorldToGridX(StartWx) / 2, 0, W - 1);
	const int32 Sy = FMath::Clamp(PathMap->WorldToGridY(StartWy) / 2, 0, H - 1);
	const int32 Gx = FMath::Clamp(PathMap->WorldToGridX(GoalWx) / 2, 0, W - 1);
	const int32 Gy = FMath::Clamp(PathMap->WorldToGridY(GoalWy) / 2, 0, H - 1);
	if (Sx == Gx && Sy == Gy)
	{
		OutWaypoints.Add(FTcnWaypoint2D{ GoalWx, GoalWy, INDEX_NONE });
		return;
	}

	const int32 Size = W * H;
	MacroGScore.SetNumUninitialized(Size);
	MacroParent.SetNumUninitialized(Size);
	MacroClosed.SetNumUninitialized(Size);
	for (int32 Index = 0; Index < Size; ++Index)
	{
		MacroGScore[Index] = 0x3fffffff;
		MacroParent[Index] = -1;
		MacroClosed[Index] = 0u;
	}
	HeapClear(MacroHeap);

	const int32 StartIdx = Sy * W + Sx;
	const int32 GoalIdx = Gy * W + Gx;
	MacroGScore[StartIdx] = 0;
	const int32 StartH = TcnPfOctileHeuristic(Gx - Sx, Gy - Sy);
	HeapPush(MacroHeap, FHeapNode{ StartIdx, StartH });

	int32 BestIdx = StartIdx;
	int32 BestH = StartH;

	auto IsMacroBlocked = [W, H, Gx, Gy, &L0](int32 Nx, int32 Ny) -> bool
	{
		if (Nx < 0 || Ny < 0 || Nx >= W || Ny >= H)
		{
			return true;
		}
		if (Nx == Gx && Ny == Gy)
		{
			return false;
		}
		return L0[Ny * W + Nx] != 0u;
	};

	while (MacroHeap.Num() > 0)
	{
		const FHeapNode Cur = HeapPop(MacroHeap);
		const int32 Ci = Cur.Idx;
		if (MacroClosed[Ci] != 0u)
		{
			continue;
		}
		MacroClosed[Ci] = 1u;
		if (Ci == GoalIdx)
		{
			BestIdx = Ci;
			break;
		}

		const int32 Cx = Ci % W;
		const int32 Cy = Ci / W;
		const int32 Ch = TcnPfOctileHeuristic(Gx - Cx, Gy - Cy);
		if (Ch < BestH)
		{
			BestH = Ch;
			BestIdx = Ci;
		}

		uint8 BlockMask = 0u;
		if (IsMacroBlocked(Cx - 1, Cy - 1)) BlockMask |= 0x01u;
		if (IsMacroBlocked(Cx,     Cy - 1)) BlockMask |= 0x02u;
		if (IsMacroBlocked(Cx + 1, Cy - 1)) BlockMask |= 0x04u;
		if (IsMacroBlocked(Cx + 1, Cy    )) BlockMask |= 0x08u;
		if (IsMacroBlocked(Cx + 1, Cy + 1)) BlockMask |= 0x10u;
		if (IsMacroBlocked(Cx,     Cy + 1)) BlockMask |= 0x20u;
		if (IsMacroBlocked(Cx - 1, Cy + 1)) BlockMask |= 0x40u;
		if (IsMacroBlocked(Cx - 1, Cy    )) BlockMask |= 0x80u;

		const int32 CurG = MacroGScore[Ci];
		for (int32 DirIdx = 0; DirIdx < 8; ++DirIdx)
		{
			const FTcnDir8Spec& Dir = TcnPfDirs8[DirIdx];
			if ((BlockMask & Dir.Mask) != 0u)
			{
				continue;
			}
			const int32 Nx = Cx + Dir.Dx;
			const int32 Ny = Cy + Dir.Dy;
			const int32 Ni = Ny * W + Nx;
			if (MacroClosed[Ni] != 0u)
			{
				continue;
			}
			const int32 Ng = CurG + Dir.Cost;
			if (Ng < MacroGScore[Ni])
			{
				MacroGScore[Ni] = Ng;
				MacroParent[Ni] = Ci;
				HeapPush(MacroHeap, FHeapNode{ Ni, Ng + TcnPfOctileHeuristic(Gx - Nx, Gy - Ny) });
			}
		}
	}

	int32 CurIdx = BestIdx;
	while (CurIdx != -1 && CurIdx != StartIdx)
	{
		const int32 Cx = CurIdx % W;
		const int32 Cy = CurIdx / W;
		// 奇数格或非整除外框的末个宏观格按实际面积取中点。
		OutWaypoints.Add(FTcnWaypoint2D{
			TcnConstants::GridCenter(Cx, CellSize * 2.0, PathMap->GetWorldWidth()),
			TcnConstants::GridCenter(Cy, CellSize * 2.0, PathMap->GetWorldHeight()),
			INDEX_NONE
		});
		CurIdx = MacroParent[CurIdx];
	}
	Algo::Reverse(OutWaypoints);

	if (OutWaypoints.Num() > 0)
	{
		OutWaypoints.Last() = FTcnWaypoint2D{ GoalWx, GoalWy, INDEX_NONE };
	}
	else
	{
		OutWaypoints.Add(FTcnWaypoint2D{ GoalWx, GoalWy, INDEX_NONE });
	}

	SimplifyMacroWaypoints(OutWaypoints);
}

FTcnLocalPathResult FTcnPathfinder::FindLocalPath(const FTcnLocalPathQuery& Query)
{
	FTcnLocalPathResult Result;
	if (!PathMap)
	{
		return Result;
	}

	const int32 W = PathMap->GetWidth();
	const int32 H = PathMap->GetHeight();
	const int32 Tier = TcnConstants::GetCollisionTier(Query.CollisionRadius, PathMap->GetCellSize());

	const int32 Sx = PathMap->WorldToGridX(Query.UnitX);
	const int32 Sy = PathMap->WorldToGridY(Query.UnitY);
	const int32 Gx = PathMap->WorldToGridX(Query.GoalX);
	const int32 Gy = PathMap->WorldToGridY(Query.GoalY);

	if (Sx == Gx && Sy == Gy)
	{
		Result.bReached = true;
		return Result;
	}

	// RAII 临时忽略自身与目标占位，确保异常/早退路径对称恢复
	FTcnFootprintIgnoreScope SelfIgnore(PathMap, Query.SelfFootprintId);
	FTcnFootprintIgnoreScope TargetIgnore(PathMap, Query.TargetFootprintId);

	++SearchStamp;
	if (SearchStamp <= 0)
	{
		SearchStamp = 1;
		FMemory::Memzero(ClosedStamp.GetData(), ClosedStamp.Num() * sizeof(int32));
		FMemory::Memzero(OpenStamp.GetData(), OpenStamp.Num() * sizeof(int32));
	}
	const int32 Stamp = SearchStamp;
	HeapClear(LocalHeap);

	const int32 StartIdx = Sy * W + Sx;
	const int32 GoalIdx = Gy * W + Gx;

	double FwdX = 1.0;
	double FwdY = 0.0;
	if (Query.bHasForwardVec)
	{
		FwdX = Query.ForwardX;
		FwdY = Query.ForwardY;
	}
	else
	{
		const double Gdx = static_cast<double>(Gx - Sx);
		const double Gdy = static_cast<double>(Gy - Sy);
		const double Glen = FMath::Sqrt(Gdx * Gdx + Gdy * Gdy);
		if (Glen > 1e-6)
		{
			FwdX = Gdx / Glen;
			FwdY = Gdy / Glen;
		}
	}
	const double LeftX = -FwdY;
	const double LeftY = FwdX;

	GScore[StartIdx] = 0;
	Parent[StartIdx] = -1;
	OpenStamp[StartIdx] = Stamp;

	const int32 StartH = TcnPfOctileHeuristic(Gx - Sx, Gy - Sy);
	HeapPush(LocalHeap, FHeapNode{ StartIdx, StartH });

	int32 BestIdx = StartIdx;
	int32 BestH = StartH;
	int32 BestG = 0;
	int32 Expanded = 0;
	bool bReached = false;

	const int32 EffTier = (Tier >= 2 && !Query.bCheckFullFootprint) ? 1 : Tier;
	const int32 Budget = FMath::Max(1, Query.Budget);
	const double RetreatDotThresh = Query.Tuning.RetreatDotThreshold;

	auto IsLocalBlocked = [this, W, H, Tier, EffTier, Sx, Sy, Gx, Gy](int32 Nx, int32 Ny) -> bool
	{
		if (Nx < 0 || Ny < 0 || Nx >= W || Ny >= H)
		{
			return true;
		}
		if (PathMap->IsStaticMaskBlocked(Nx, Ny))
		{
			return true;
		}
		if (Tier >= 1)
		{
			for (int32 Oy = -1; Oy <= 1; ++Oy)
			{
				const int32 TestY = Ny + Oy;
				if (TestY < 0 || TestY >= H)
				{
					continue;
				}
				for (int32 Ox = -1; Ox <= 1; ++Ox)
				{
					const int32 TestX = Nx + Ox;
					if (TestX >= 0 && TestX < W && PathMap->IsStaticMaskBlocked(TestX, TestY))
					{
						const int32 DistStart = FMath::Abs(Nx - Sx) + FMath::Abs(Ny - Sy);
						const int32 DistGoal = FMath::Abs(Nx - Gx) + FMath::Abs(Ny - Gy);
						if (DistStart > 1 && DistGoal > 1)
						{
							return true;
						}
					}
				}
			}
		}
		return !PathMap->IsCenterPassableDynamic(Nx, Ny, EffTier);
	};

	while (LocalHeap.Num() > 0 && Expanded < Budget)
	{
		const FHeapNode Cur = HeapPop(LocalHeap);
		const int32 Ci = Cur.Idx;
		if (ClosedStamp[Ci] == Stamp)
		{
			continue;
		}
		ClosedStamp[Ci] = Stamp;
		++Expanded;
		++FrameLocalBudgetUsed;

		const int32 Cx = Ci % W;
		const int32 Cy = Ci / W;
		const int32 CurG = GScore[Ci];
		const int32 Ch = TcnPfOctileHeuristic(Gx - Cx, Gy - Cy);

		if (Ci == GoalIdx || Ch <= TcnConstants::CostDiagonal)
		{
			BestIdx = Ci;
			BestH = Ch;
			BestG = CurG;
			bReached = true;
			break;
		}
		if (Ch < BestH)
		{
			BestH = Ch;
			BestIdx = Ci;
			BestG = CurG;
		}

		uint8 BlockMask = 0u;
		if (IsLocalBlocked(Cx - 1, Cy - 1)) BlockMask |= 0x01u;
		if (IsLocalBlocked(Cx,     Cy - 1)) BlockMask |= 0x02u;
		if (IsLocalBlocked(Cx + 1, Cy - 1)) BlockMask |= 0x04u;
		if (IsLocalBlocked(Cx + 1, Cy    )) BlockMask |= 0x08u;
		if (IsLocalBlocked(Cx + 1, Cy + 1)) BlockMask |= 0x10u;
		if (IsLocalBlocked(Cx,     Cy + 1)) BlockMask |= 0x20u;
		if (IsLocalBlocked(Cx - 1, Cy + 1)) BlockMask |= 0x40u;
		if (IsLocalBlocked(Cx - 1, Cy    )) BlockMask |= 0x80u;

		for (int32 DirIdx = 0; DirIdx < 8; ++DirIdx)
		{
			const FTcnDir8Spec& Dir = TcnPfDirs8[DirIdx];
			if ((BlockMask & Dir.Mask) != 0u)
			{
				continue;
			}
			const int32 Nx = Cx + Dir.Dx;
			const int32 Ny = Cy + Dir.Dy;
			const int32 Ni = Ny * W + Nx;
			if (ClosedStamp[Ni] == Stamp)
			{
				continue;
			}

			const double InvLen = Dir.bDiag ? 0.70710678 : 1.0;
			const double StepFwd = (static_cast<double>(Dir.Dx) * FwdX + static_cast<double>(Dir.Dy) * FwdY) * InvLen;

			// 前向/侧向实达探测：起点第一步禁退 + 整条走廊禁止退入起点后方超过 0.5 格
			if (Query.bForbidRetreat)
			{
				if (Ci == StartIdx && StepFwd < RetreatDotThresh)
				{
					continue;
				}
				const double RelFwd = static_cast<double>(Nx - Sx) * FwdX + static_cast<double>(Ny - Sy) * FwdY;
				if (RelFwd < TcnConstants::CorridorForbidRetreatCells)
				{
					continue;
				}
			}

			int32 EdgeCost = Dir.Cost;

			if (Query.BypassSide != 0)
			{
				const double RelSide = static_cast<double>(Nx - Sx) * LeftX + static_cast<double>(Ny - Sy) * LeftY;
				if (RelSide * static_cast<double>(Query.BypassSide) < -0.5)
				{
					EdgeCost += TcnConstants::BypassSidePenalty;
				}
			}

			if (StepFwd < RetreatDotThresh)
			{
				EdgeCost += Query.Tuning.BackPenalty;
			}

			if (TcnPfContainsRecentCell(Query.RecentCells, Query.RecentCellCount, Ni))
			{
				EdgeCost += Query.Tuning.RevisitPenalty;
			}

			const int32 Ng = CurG + EdgeCost;
			if (OpenStamp[Ni] != Stamp || Ng < GScore[Ni])
			{
				GScore[Ni] = Ng;
				Parent[Ni] = Ci;
				OpenStamp[Ni] = Stamp;
				const int32 Nh = TcnPfOctileHeuristic(Gx - Nx, Gy - Ny);
				int32 TieBias = 0;
				if (Query.BypassSide != 0)
				{
					const double SideProj = static_cast<double>(Nx - Sx) * LeftX + static_cast<double>(Ny - Sy) * LeftY;
					if (SideProj * static_cast<double>(Query.BypassSide) > 0.0)
					{
						TieBias = -TcnConstants::BypassSideTieBias;
					}
				}
				HeapPush(LocalHeap, FHeapNode{ Ni, Ng + Nh + TieBias });
			}
		}
	}

	int32 CurIdx = BestIdx;
	while (CurIdx != -1 && CurIdx != StartIdx)
	{
		const int32 Cx = CurIdx % W;
		const int32 Cy = CurIdx / W;
		Result.Waypoints.Add(FTcnWaypoint2D{ PathMap->GridToWorldX(Cx), PathMap->GridToWorldY(Cy), CurIdx });
		CurIdx = Parent[CurIdx];
	}
	Algo::Reverse(Result.Waypoints);

	int32 TrimCount = 0;
	while (TrimCount < Result.Waypoints.Num())
	{
		const double Dx = Result.Waypoints[TrimCount].X - Query.UnitX;
		const double Dy = Result.Waypoints[TrimCount].Y - Query.UnitY;
		if (FMath::Sqrt(Dx * Dx + Dy * Dy) < 20.0)
		{
			++TrimCount;
		}
		else
		{
			break;
		}
	}
	if (TrimCount > 0)
	{
		Result.Waypoints.RemoveAt(0, TrimCount, EAllowShrinking::No);
	}

	Result.bPartial = !bReached && Result.Waypoints.Num() > 0;
	Result.Expanded = Expanded;
	Result.bReached = bReached;
	Result.TotalCost = BestG + BestH;
	return Result;
}

// Copyright Tirefly. All Rights Reserved.

#include "StaticProvider/TcnGridNavProvider.h"

FTcnGridNavProvider::FTcnGridNavProvider(
	int32 InGridWidth,
	int32 InGridHeight,
	double InCellSize,
	double InBoardOriginZ)
{
	Reset(InGridWidth, InGridHeight, InCellSize, InBoardOriginZ);
}

void FTcnGridNavProvider::Reset(
	int32 InGridWidth,
	int32 InGridHeight,
	double InCellSize,
	double InBoardOriginZ)
{
	GridWidth = FMath::Max(1, InGridWidth);
	GridHeight = FMath::Max(1, InGridHeight);
	CellSize = (InCellSize > 0.0) ? InCellSize : TcnConstants::DefaultCellSize;
	BoardOriginZ = InBoardOriginZ;
	StaticBlockedMask.Init(0u, GridWidth * GridHeight);
}

void FTcnGridNavProvider::ClearStaticObstacles()
{
	FMemory::Memzero(StaticBlockedMask.GetData(), StaticBlockedMask.Num() * sizeof(uint8));
}

void FTcnGridNavProvider::AddStaticRect(const FTcnRect2D& WorldRect)
{
	if (WorldRect.MaxX <= WorldRect.MinX || WorldRect.MaxY <= WorldRect.MinY)
	{
		return;
	}

	const int32 MinCx = FMath::Clamp(FMath::FloorToInt(WorldRect.MinX / CellSize), 0, GridWidth - 1);
	const int32 MaxCx = FMath::Clamp(FMath::FloorToInt((WorldRect.MaxX - 1e-6) / CellSize), 0, GridWidth - 1);
	const int32 MinCy = FMath::Clamp(FMath::FloorToInt(WorldRect.MinY / CellSize), 0, GridHeight - 1);
	const int32 MaxCy = FMath::Clamp(FMath::FloorToInt((WorldRect.MaxY - 1e-6) / CellSize), 0, GridHeight - 1);

	for (int32 Cy = MinCy; Cy <= MaxCy; ++Cy)
	{
		const int32 RowOffset = Cy * GridWidth;
		for (int32 Cx = MinCx; Cx <= MaxCx; ++Cx)
		{
			StaticBlockedMask[RowOffset + Cx] = 1u;
		}
	}
}

void FTcnGridNavProvider::SetStaticBlockedCell(int32 CellX, int32 CellY, bool bBlocked)
{
	if (CellX < 0 || CellX >= GridWidth || CellY < 0 || CellY >= GridHeight)
	{
		return;
	}
	StaticBlockedMask[CellY * GridWidth + CellX] = bBlocked ? 1u : 0u;
}

double FTcnGridNavProvider::GetCellSize() const
{
	return CellSize;
}

int32 FTcnGridNavProvider::GetGridWidth() const
{
	return GridWidth;
}

int32 FTcnGridNavProvider::GetGridHeight() const
{
	return GridHeight;
}

double FTcnGridNavProvider::GetBoardOriginZ() const
{
	return BoardOriginZ;
}

bool FTcnGridNavProvider::IsStaticBlockedCell(int32 CellX, int32 CellY) const
{
	if (CellX < 0 || CellX >= GridWidth || CellY < 0 || CellY >= GridHeight)
	{
		return true;
	}
	return StaticBlockedMask[CellY * GridWidth + CellX] != 0u;
}

void FTcnGridNavProvider::FillInitialStaticBlockedMask(TArray<uint8>& OutBlockedMask) const
{
	OutBlockedMask = StaticBlockedMask;
}

double FTcnGridNavProvider::SampleSurfaceHeightZ(double WorldX, double WorldY) const
{
	return BoardOriginZ;
}

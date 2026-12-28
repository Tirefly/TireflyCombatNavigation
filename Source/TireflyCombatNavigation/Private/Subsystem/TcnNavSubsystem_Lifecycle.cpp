// Copyright Tirefly. All Rights Reserved.

#include "Subsystem/TcnNavSubsystem.h"



FTcnNavWorldState UTcnNavSubsystem::GetNavWorldState(FTcnNavWorldHandle WorldHandle) const
{
	FTcnNavWorldState State;
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return State;
	}

	const FTcnNavWorld& Kernel = Managed->KernelWorld;
	const FTcnPathMap& Map = Kernel.GetPathMap();
	State.bValid = true;
	State.WorldHandle = WorldHandle;
	State.SimulationId = Kernel.GetSimulationId();
	State.BoardOrigin = Managed->Board.Origin;
	State.BoardYawDegrees = FMath::RadiansToDegrees(Managed->Board.YawRadians);
	State.PhysicalSize = FVector2D(Map.GetWorldWidth(), Map.GetWorldHeight());
	State.GridSize = FIntPoint(Map.GetWidth(), Map.GetHeight());
	State.CellSize = Map.GetCellSize();
	State.GroundSource = GetGroundSource(WorldHandle);
	State.StaticObstacleCount = Map.GetStaticObstacleCount();
	State.Diagnostics = Kernel.GetDiagnostics();
	// 动态墙可能刚刚在两个固定帧之间被添加或移除。
	State.Diagnostics.ActiveWallCount = Map.GetActiveDynamicWallCount();
	State.bAutoTick = Managed->bAutoTick;
	State.FixedAccumulator = Managed->FixedAccumulator;
	State.InterpolationCount = Managed->PrevPoses.Num();
	State.ClusterCount = Kernel.GetClusterCount();
	State.PendingEventCount = Kernel.GetPendingEventCount() + Managed->PendingDispatchCount;
	State.UnitFootprintCount = Map.CountActiveUnitFootprintsInMap();
	State.LocalBudgetUsed = Kernel.GetLocalBudgetUsed();
	for (const FTcnUnitRecord& Unit : Kernel.GetUnits())
	{
		if (!Unit.bActive)
		{
			continue;
		}
		State.PathPointCount += Unit.MacroPath.Num() + Unit.LocalPath.Num();
		if (Unit.ForcedMotion.bActive && Unit.ForcedMotion.bReserved)
		{
			++State.ForcedReservationCount;
		}
	}
	return State;
}

FTcnNavResetResult UTcnNavSubsystem::ResetNavWorldWithResult(FTcnNavWorldHandle WorldHandle)
{
	FTcnNavResetResult Result;
	Result.Before = GetNavWorldState(WorldHandle);
	if (Result.Before.bValid)
	{
		ResetNavWorld(WorldHandle);
		Result.After = GetNavWorldState(WorldHandle);
		Result.bSuccess = Result.After.bValid && Result.After.SimulationId != Result.Before.SimulationId;
	}
	return Result;
}

bool UTcnNavSubsystem::IsSimulationCurrent(
	FTcnNavWorldHandle WorldHandle,
	int64 SimulationId) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	return Managed && Managed->KernelWorld.GetSimulationId() == SimulationId;
}

bool UTcnNavSubsystem::IsUnitValidInWorld(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	return Managed && Managed->KernelWorld.IsValidUnit(UnitHandle);
}

bool UTcnNavSubsystem::IsDynamicWallValidInWorld(
	FTcnNavWorldHandle WorldHandle,
	FTcnDynamicWallHandle WallHandle) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	return Managed && Managed->KernelWorld.GetPathMap().GetDynamicWall(WallHandle) != nullptr;
}

bool UTcnNavSubsystem::IsLandingValidInWorld(
	FTcnNavWorldHandle WorldHandle,
	FTcnLandingHandle Reservation) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	return Managed && Reservation.World == WorldHandle && Managed->KernelWorld.IsLandingValid(Reservation);
}

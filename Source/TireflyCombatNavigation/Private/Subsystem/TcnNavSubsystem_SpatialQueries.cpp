// Copyright Tirefly. All Rights Reserved.

#include "Subsystem/TcnNavSubsystem.h"



namespace
{
	// 返回场地局部矩形。保留独立水平朝向，不能只旋转中心点。
	FTcnStaticObstacleParams TcnObstacleToLocal(
		const FTcnBoardTransform& Board,
		const FTcnStaticObstacleParams& Params)
	{
		FTcnStaticObstacleParams Local = Params;
		Local.Center = Board.ToLocalXY(Params.Center);
		Local.YawDegrees -= FMath::RadiansToDegrees(Board.YawRadians);
		return Local;
	}
}



FTcnStaticObstacleHandle UTcnNavSubsystem::AddStaticObstacle(
	FTcnNavWorldHandle WorldHandle,
	const FTcnStaticObstacleParams& Params)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || Params.Center.ContainsNaN() || Params.Size.ContainsNaN() || !FMath::IsFinite(Params.YawDegrees))
	{
		return {};
	}
	FTcnStaticObstacleHandle Handle = Managed->KernelWorld.AddStaticObstacle(TcnObstacleToLocal(Managed->Board, Params));
	if (Handle.IsValid())
	{
		Handle.World = WorldHandle;
	}
	return Handle;
}

bool UTcnNavSubsystem::ReplaceStaticObstacle(
	FTcnNavWorldHandle WorldHandle,
	FTcnStaticObstacleHandle Handle,
	const FTcnStaticObstacleParams& Params)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || Handle.World != WorldHandle || Params.Center.ContainsNaN() ||
		Params.Size.ContainsNaN() || !FMath::IsFinite(Params.YawDegrees))
	{
		return false;
	}
	return Managed->KernelWorld.ReplaceStaticObstacle(Handle, TcnObstacleToLocal(Managed->Board, Params));
}

bool UTcnNavSubsystem::RemoveStaticObstacle(
	FTcnNavWorldHandle WorldHandle,
	FTcnStaticObstacleHandle Handle)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	return Managed && Handle.World == WorldHandle && Managed->KernelWorld.RemoveStaticObstacle(Handle);
}

bool UTcnNavSubsystem::RefreshStaticObstacle(
	FTcnNavWorldHandle WorldHandle,
	FTcnStaticObstacleHandle Handle)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	return Managed && Handle.World == WorldHandle && Managed->KernelWorld.RefreshStaticObstacle(Handle);
}

bool UTcnNavSubsystem::TryGetStaticObstacleCells(
	FTcnNavWorldHandle WorldHandle,
	FTcnStaticObstacleHandle Handle,
	TArray<FIntPoint>& OutCells) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || Handle.World != WorldHandle)
	{
		OutCells.Reset();
		return false;
	}
	return Managed->KernelWorld.GetPathMap().TryGetObstacleCells(Handle, OutCells);
}

ETcnGroundSource UTcnNavSubsystem::GetGroundSource(FTcnNavWorldHandle WorldHandle) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	return Managed && Managed->StaticProvider ? Managed->StaticProvider->GetGroundSource() : ETcnGroundSource::GS_Invalid;
}

bool UTcnNavSubsystem::TryGetNavCell(
	FTcnNavWorldHandle WorldHandle,
	FIntPoint Cell,
	FTcnCellInfo& OutCell) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || !Managed->StaticProvider)
	{
		OutCell = FTcnCellInfo{};
		return false;
	}

	const FTcnPathMap& Map = Managed->KernelWorld.GetPathMap();
	const bool bInBounds = Map.ReadCellLayers(Cell, Managed->KernelWorld.GetUnits(), OutCell);
	if (!bInBounds)
	{
		return false;
	}
	const FVector2D Local(Map.GridToWorldX(Cell.X), Map.GridToWorldY(Cell.Y));
	OutCell.GroundSource = Managed->StaticProvider->GetGroundSource();
	Managed->KernelWorld.AppendLandingReservations(OutCell);
	for (FTcnLandingHandle& Reservation : OutCell.LandingReservations)
	{
		Reservation.World = WorldHandle;
	}
	OutCell.WorldCenter = Managed->Board.AtHeight(Local, Managed->StaticProvider->SampleSurfaceHeightZ(Local.X, Local.Y));
	return true;
}

bool UTcnNavSubsystem::TryGetNavCellAtWorld(
	FTcnNavWorldHandle WorldHandle,
	FVector WorldPosition,
	FTcnCellInfo& OutCell) const
{
	OutCell = FTcnCellInfo{};
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || !FMath::IsFinite(WorldPosition.X) || !FMath::IsFinite(WorldPosition.Y))
	{
		return false;
	}
	const FVector2D Local = Managed->Board.ToLocalXY(FVector2D(WorldPosition));
	const FTcnPathMap& Map = Managed->KernelWorld.GetPathMap();
	// 边线属于物理矩形。格索引的夹取只可吸收边线舍入，不能把真正界外点算作最后一个格。
	if (Local.ContainsNaN() || Local.X < -UE_DOUBLE_SMALL_NUMBER || Local.Y < -UE_DOUBLE_SMALL_NUMBER ||
		Local.X > Map.GetWorldWidth() + UE_DOUBLE_SMALL_NUMBER || Local.Y > Map.GetWorldHeight() + UE_DOUBLE_SMALL_NUMBER)
	{
		return false;
	}
	const FIntPoint Cell(Map.WorldToGridX(Local.X), Map.WorldToGridY(Local.Y));
	return TryGetNavCell(WorldHandle, Cell, OutCell);
}

bool UTcnNavSubsystem::TryGetUnitPath(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle,
	FTcnPathInfo& OutPath) const
{
	OutPath = FTcnPathInfo{};
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || !Managed->StaticProvider || !Managed->KernelWorld.IsValidUnit(UnitHandle))
	{
		return false;
	}

	const FTcnNavWorld& Kernel = Managed->KernelWorld;
	const FTcnUnitRecord& Unit = Kernel.GetUnits()[UnitHandle.Index];
	auto GroundPosition = [Managed](double X, double Y)
	{
		return Managed->Board.AtHeight(FVector2D(X, Y), Managed->StaticProvider->SampleSurfaceHeightZ(X, Y));
	};
	OutPath.OrderType = Unit.OrderType;
	if (Unit.OrderType == ETcnOrderType::MoveToPoint)
	{
		OutPath.bHasGoal = true;
		OutPath.WorldGoal = GroundPosition(Unit.GoalX, Unit.GoalY);
	}
	else if (Unit.OrderType == ETcnOrderType::PursueTarget && Kernel.IsValidUnit(Unit.TargetHandle))
	{
		// 读取当前有效追击点，沿用实际推进时对不同半径目标的边界处理。
		const FTcnUnitRecord& Target = Kernel.GetUnits()[Unit.TargetHandle.Index];
		const FVector2D Goal = Kernel.GetPathMap().ClampCircleCenter(FVector2D(Target.X, Target.Y), Unit.CollisionRadius);
		OutPath.bHasGoal = true;
		OutPath.Target = Unit.TargetHandle;
		OutPath.WorldGoal = GroundPosition(Goal.X, Goal.Y);
	}

	if (Unit.ForcedMotion.bActive && Unit.ForcedMotion.bReserved)
	{
		OutPath.bHasReservation = true;
		OutPath.ReservedLanding = GroundPosition(Unit.ForcedMotion.EndX, Unit.ForcedMotion.EndY);
	}
	for (const FTcnWaypoint2D& Point : Unit.LocalPath)
	{
		OutPath.LocalPath.Add(GroundPosition(Point.X, Point.Y));
	}
	for (const FTcnWaypoint2D& Point : Unit.MacroPath)
	{
		OutPath.MacroPath.Add(GroundPosition(Point.X, Point.Y));
	}
	return true;
}

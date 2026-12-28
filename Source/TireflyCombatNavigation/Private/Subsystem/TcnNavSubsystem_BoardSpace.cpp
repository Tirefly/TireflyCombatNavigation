// Copyright Tirefly. All Rights Reserved.

#include "Subsystem/TcnNavSubsystem.h"

namespace
{
	// 注册与预检共用同一输入变换，不修改调用方提供的位姿。
	FTcnUnitSpawnParams TcnLocalSpawn(
		const FTcnBoardTransform& Board,
		const FTcnUnitSpawnParams& Spawn)
	{
		FTcnUnitSpawnParams Local = Spawn;
		const FVector2D Position = Board.ToLocalXY(FVector2D(Spawn.X, Spawn.Y));
		Local.X = Position.X;
		Local.Y = Position.Y;
		Local.Facing -= Board.YawRadians;
		return Local;
	}
}



FTcnBoardTransform UTcnNavSubsystem::GetBoardTransform(FTcnNavWorldHandle WorldHandle) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	return Managed ? Managed->Board : FTcnBoardTransform{};
}

bool UTcnNavSubsystem::NavLocalToWorld(
	FTcnNavWorldHandle WorldHandle,
	FVector LocalPosition,
	FVector& OutWorldPosition) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || LocalPosition.ContainsNaN())
	{
		return false;
	}
	OutWorldPosition = Managed->Board.AtHeight(FVector2D(LocalPosition), Managed->Board.Origin.Z + LocalPosition.Z);
	return true;
}

bool UTcnNavSubsystem::NavWorldToLocal(
	FTcnNavWorldHandle WorldHandle,
	FVector WorldPosition,
	FVector& OutLocalPosition) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || WorldPosition.ContainsNaN())
	{
		return false;
	}
	OutLocalPosition = FVector(Managed->Board.ToLocalXY(FVector2D(WorldPosition)), WorldPosition.Z - Managed->Board.Origin.Z);
	return true;
}

bool UTcnNavSubsystem::NavLocalVectorToWorld(
	FTcnNavWorldHandle WorldHandle,
	FVector LocalVector,
	FVector& OutWorldVector) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || LocalVector.ContainsNaN())
	{
		return false;
	}
	OutWorldVector = FVector(Managed->Board.ToWorldVector(FVector2D(LocalVector)), LocalVector.Z);
	return true;
}

bool UTcnNavSubsystem::NavWorldVectorToLocal(
	FTcnNavWorldHandle WorldHandle,
	FVector WorldVector,
	FVector& OutLocalVector) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed || WorldVector.ContainsNaN())
	{
		return false;
	}
	OutLocalVector = FVector(Managed->Board.ToLocalVector(FVector2D(WorldVector)), WorldVector.Z);
	return true;
}

ETcnRegistrationResult UTcnNavSubsystem::CheckUnitRegistration(
	FTcnNavWorldHandle WorldHandle,
	const FTcnUnitSpawnParams& SpawnParams) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return ETcnRegistrationResult::RR_InvalidWorld;
	}
	return Managed->KernelWorld.CheckUnitRegistration(TcnLocalSpawn(Managed->Board, SpawnParams));
}

bool UTcnNavSubsystem::TryRegisterUnit(
	FTcnNavWorldHandle WorldHandle,
	const FTcnUnitSpawnParams& SpawnParams,
	FTcnUnitHandle& OutUnit,
	ETcnRegistrationResult& OutResult)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		OutUnit.Reset();
		OutResult = ETcnRegistrationResult::RR_InvalidWorld;
		return false;
	}

	OutUnit = Managed->KernelWorld.RegisterUnit(TcnLocalSpawn(Managed->Board, SpawnParams), &OutResult);
	if (!OutUnit.IsValid())
	{
		return false;
	}

	// 首帧使用真实登记位姿，避免插值借用旧槽位中的位置。
	FTcnUnitNavSnapshot Snap;
	Managed->KernelWorld.GetUnitSnapshot(OutUnit, Snap);
	Managed->PrevPoses.Add(OutUnit.Index, FPrevUnitPose{ Snap.X, Snap.Y, Snap.Z, Snap.Facing });
	return true;
}

bool UTcnNavSubsystem::SetUnitFacing(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle,
	double WorldFacingRadians)
{
	FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		return false;
	}

	const double LocalFacing = WorldFacingRadians - Managed->Board.YawRadians;
	if (!Managed->KernelWorld.SetUnitFacing(UnitHandle, LocalFacing))
	{
		return false;
	}
	if (FPrevUnitPose* Previous = Managed->PrevPoses.Find(UnitHandle.Index))
	{
		Previous->Facing = LocalFacing;
	}
	return true;
}

bool UTcnNavSubsystem::TryGetLocalUnitSnapshot(
	FTcnNavWorldHandle WorldHandle,
	FTcnUnitHandle UnitHandle,
	FTcnUnitNavSnapshot& OutSnapshot) const
{
	const FManagedNavWorld* Managed = FindManagedWorld(WorldHandle);
	if (!Managed)
	{
		OutSnapshot = FTcnUnitNavSnapshot{};
		return false;
	}
	return Managed->KernelWorld.GetUnitSnapshot(UnitHandle, OutSnapshot);
}

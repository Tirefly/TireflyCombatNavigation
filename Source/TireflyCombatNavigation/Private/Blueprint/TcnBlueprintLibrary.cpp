// Copyright Tirefly. All Rights Reserved.

#include "Blueprint/TcnBlueprintLibrary.h"
#include "Types/TcnConstants.h"

bool UTcnBlueprintLibrary::IsNavWorldHandleValid(FTcnNavWorldHandle Handle)
{
	return Handle.IsValid();
}

bool UTcnBlueprintLibrary::EqualEqual_NavWorldHandle(FTcnNavWorldHandle A, FTcnNavWorldHandle B)
{
	return A == B;
}

bool UTcnBlueprintLibrary::IsUnitHandleValid(FTcnUnitHandle Handle)
{
	return Handle.IsValid();
}

bool UTcnBlueprintLibrary::EqualEqual_UnitHandle(FTcnUnitHandle A, FTcnUnitHandle B)
{
	return A == B;
}

bool UTcnBlueprintLibrary::IsDynamicWallHandleValid(FTcnDynamicWallHandle Handle)
{
	return Handle.IsValid();
}

bool UTcnBlueprintLibrary::EqualEqual_DynamicWallHandle(FTcnDynamicWallHandle A, FTcnDynamicWallHandle B)
{
	return A == B;
}

bool UTcnBlueprintLibrary::IsStaticObstacleHandleValid(FTcnStaticObstacleHandle Handle)
{
	return Handle.IsValid();
}

bool UTcnBlueprintLibrary::IsLandingHandleValid(FTcnLandingHandle Handle)
{
	return Handle.IsValid();
}

bool UTcnBlueprintLibrary::EqualEqual_LandingHandle(
	FTcnLandingHandle A,
	FTcnLandingHandle B)
{
	return A == B;
}

bool UTcnBlueprintLibrary::EqualEqual_StaticObstacleHandle(
	FTcnStaticObstacleHandle A,
	FTcnStaticObstacleHandle B)
{
	return A == B;
}

double UTcnBlueprintLibrary::ComputeEdgeDistance2D(FVector LocationA, double RadiusA, FVector LocationB, double RadiusB)
{
	const double CenterDist = FVector::Dist2D(LocationA, LocationB);
	return CenterDist - (RadiusA + RadiusB);
}

bool UTcnBlueprintLibrary::HasNavFlag(int32 NavFlags, int32 FlagMask)
{
	return (NavFlags & FlagMask) != 0;
}

int32 UTcnBlueprintLibrary::GetNavFlagArrived()
{
	return static_cast<int32>(TcnNavFlags::Arrived);
}

int32 UTcnBlueprintLibrary::GetNavFlagBlocked()
{
	return static_cast<int32>(TcnNavFlags::Blocked);
}

int32 UTcnBlueprintLibrary::GetNavFlagPartial()
{
	return static_cast<int32>(TcnNavFlags::Partial);
}

// Copyright Tirefly. All Rights Reserved.

#include "Component/TcnNavSyncComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Subsystem/TcnNavSubsystem.h"

UTcnNavSyncComponent::UTcnNavSyncComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UTcnNavSyncComponent::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ApplyPoseFromSubsystem(DeltaTime, false);
}

void UTcnNavSyncComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bUnregisterUnitOnEndPlay && IsBoundToNavUnit())
	{
		if (UWorld* World = GetWorld())
		{
			if (UTcnNavSubsystem* NavSubsystem = World->GetSubsystem<UTcnNavSubsystem>())
			{
				NavSubsystem->UnregisterUnit(WorldHandle, UnitHandle);
			}
		}
	}
	UnbindFromNavUnit();
	Super::EndPlay(EndPlayReason);
}

void UTcnNavSyncComponent::BindToNavUnit(FTcnNavWorldHandle InWorldHandle, FTcnUnitHandle InUnitHandle)
{
	UWorld* World = GetWorld();
	UTcnNavSubsystem* Navigation = World ? World->GetSubsystem<UTcnNavSubsystem>() : nullptr;
	if (!Navigation || !Navigation->IsUnitValidInWorld(InWorldHandle, InUnitHandle))
	{
		return;
	}
	WorldHandle = InWorldHandle;
	UnitHandle = InUnitHandle;
	SetComponentTickEnabled(true);
	ApplyPoseFromSubsystem(0.0f, true);
}

void UTcnNavSyncComponent::UnbindFromNavUnit()
{
	WorldHandle = FTcnNavWorldHandle{};
	UnitHandle = FTcnUnitHandle{};
	SetComponentTickEnabled(false);
}

bool UTcnNavSyncComponent::IsBoundToNavUnit() const
{
	UWorld* World = GetWorld();
	const UTcnNavSubsystem* Navigation = World ? World->GetSubsystem<UTcnNavSubsystem>() : nullptr;
	return Navigation && Navigation->IsUnitValidInWorld(WorldHandle, UnitHandle);
}

bool UTcnNavSyncComponent::UnbindIfMatches(
	FTcnNavWorldHandle ExpectedWorld,
	FTcnUnitHandle ExpectedUnit)
{
	if (!ExpectedUnit.IsValid() || ExpectedWorld != WorldHandle || ExpectedUnit != UnitHandle)
	{
		return false;
	}
	UnbindFromNavUnit();
	return true;
}

bool UTcnNavSyncComponent::SyncNow()
{
	return ApplyPoseFromSubsystem(0.0f, true);
}

bool UTcnNavSyncComponent::ApplyPoseFromSubsystem(float DeltaTime, bool bSnapRotation)
{
	if (!IsBoundToNavUnit())
	{
		UnbindFromNavUnit();
		return false;
	}

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return false;
	}

	UTcnNavSubsystem* NavSubsystem = World->GetSubsystem<UTcnNavSubsystem>();
	if (!NavSubsystem)
	{
		return false;
	}

	const FTcnUnitInterpolatedPose Pose = NavSubsystem->GetUnitInterpolatedPose(WorldHandle, UnitHandle);
	if (!Pose.Handle.IsValid())
	{
		return false;
	}

	FVector NewLocation = Pose.Location;
	if (bSyncZFromSurface)
	{
		NewLocation.Z += static_cast<double>(VisualZOffset);
	}
	else
	{
		NewLocation.Z = Owner->GetActorLocation().Z;
	}
	Owner->SetActorLocation(NewLocation, false, nullptr, ETeleportType::TeleportPhysics);

	if (bSyncActorRotation)
	{
		const FRotator CurrentRot = Owner->GetActorRotation();
		const FRotator TargetRot(CurrentRot.Pitch, Pose.YawDegrees + static_cast<double>(FacingYawOffsetDegrees), CurrentRot.Roll);
		if (bSnapRotation || RotationInterpSpeed <= 0.0f || DeltaTime <= 0.0f)
		{
			Owner->SetActorRotation(TargetRot);
		}
		else
		{
			const FRotator InterpRot = FMath::RInterpTo(CurrentRot, TargetRot, DeltaTime, RotationInterpSpeed);
			Owner->SetActorRotation(InterpRot);
		}
	}

	return true;
}

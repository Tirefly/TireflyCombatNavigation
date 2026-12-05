// Copyright Tirefly. All Rights Reserved.

#include "Demo/TcnDemoCameraPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/SpringArmComponent.h"

ATcnDemoCameraPawn::ATcnDemoCameraPawn()
{
	PrimaryActorTick.bCanEverTick = false;

	CameraRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CameraRoot"));
	SetRootComponent(CameraRoot);

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(CameraRoot);
	SpringArm->bDoCollisionTest = false;
	SpringArm->bEnableCameraLag = false;
	SpringArm->bUsePawnControlRotation = false;
	SpringArm->bInheritPitch = false;
	SpringArm->bInheritYaw = false;
	SpringArm->bInheritRoll = false;
	SpringArm->TargetArmLength = static_cast<float>(DefaultDistance);
	// Yaw = -90°：屏幕向右为 +X（蓝左红右），屏幕向上为 -Y（与 3D-WebDemo 视角 1:1 对齐）
	SpringArm->SetRelativeRotation(FRotator(-DefaultPitchDeg, -90.0, 0.0));

	CameraComp = CreateDefaultSubobject<UCameraComponent>(TEXT("CameraComp"));
	CameraComp->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	CameraComp->bUsePawnControlRotation = false;
	CameraComp->FieldOfView = 45.0f;
}

void ATcnDemoCameraPawn::BeginPlay()
{
	Super::BeginPlay();
	CurrentDistance = DefaultDistance;
	CurrentPitchDeg = DefaultPitchDeg;
	ApplyCameraTransform();
}

void ATcnDemoCameraPawn::ConfigureBoardBounds(const FVector& InBoardCenter, double InHalfWidth, double InHalfHeight)
{
	BoardCenter = InBoardCenter;
	BoardHalfWidth = FMath::Max(128.0, InHalfWidth);
	BoardHalfHeight = FMath::Max(128.0, InHalfHeight);
	ClampLocationToBounds();
}

void ATcnDemoCameraPawn::ResetCamera()
{
	SetActorLocation(BoardCenter);
	CurrentDistance = DefaultDistance;
	CurrentPitchDeg = DefaultPitchDeg;
	ApplyCameraTransform();
}

void ATcnDemoCameraPawn::PanCameraScreen(double RightInput, double UpInput, double DeltaTime)
{
	if (FMath::IsNearlyZero(RightInput) && FMath::IsNearlyZero(UpInput))
	{
		return;
	}
	const double ZoomRatio = FMath::Clamp(CurrentDistance / FMath::Max(1.0, DefaultDistance), 0.45, 2.0);
	const double Step = BasePanSpeed * ZoomRatio * FMath::Max(0.0, DeltaTime);
	// 屏幕向右为 +X，屏幕向上为 -Y
	PanCameraWorld(FVector2D(RightInput * Step, -UpInput * Step));
}

void ATcnDemoCameraPawn::PanCameraWorld(const FVector2D& WorldDelta)
{
	FVector Loc = GetActorLocation();
	Loc.X += WorldDelta.X;
	Loc.Y += WorldDelta.Y;
	Loc.Z = BoardCenter.Z;
	SetActorLocation(Loc);
	ClampLocationToBounds();
}

void ATcnDemoCameraPawn::ZoomCamera(double WheelSteps)
{
	if (FMath::IsNearlyZero(WheelSteps))
	{
		return;
	}
	CurrentDistance = FMath::Clamp(CurrentDistance - WheelSteps * ZoomStepDistance, MinDistance, MaxDistance);
	const double Denom = FMath::Max(1.0, MaxDistance - MinDistance);
	const double Alpha = FMath::Clamp((CurrentDistance - MinDistance) / Denom, 0.0, 1.0);
	CurrentPitchDeg = FMath::Lerp(MinPitchDeg, MaxPitchDeg, Alpha);
	ApplyCameraTransform();
}

void ATcnDemoCameraPawn::ApplyCameraTransform()
{
	if (SpringArm)
	{
		SpringArm->TargetArmLength = static_cast<float>(CurrentDistance);
		SpringArm->SetRelativeRotation(FRotator(-CurrentPitchDeg, -90.0, 0.0));
	}
}

void ATcnDemoCameraPawn::ClampLocationToBounds()
{
	constexpr double Margin = 180.0;
	FVector Loc = GetActorLocation();
	Loc.X = FMath::Clamp(Loc.X, BoardCenter.X - BoardHalfWidth - Margin, BoardCenter.X + BoardHalfWidth + Margin);
	Loc.Y = FMath::Clamp(Loc.Y, BoardCenter.Y - BoardHalfHeight - Margin, BoardCenter.Y + BoardHalfHeight + Margin);
	Loc.Z = BoardCenter.Z;
	SetActorLocation(Loc);
}

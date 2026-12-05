// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "TcnDemoCameraPawn.generated.h"

class UCameraComponent;
class USceneComponent;
class USpringArmComponent;

#pragma region DemoCameraPawn

/**
 * WC3 经典俯视角战术相机 Pawn：
 * - 默认 56° 俯角、距离 1520 cm；
 * - 滚轮缩放范围 680–2650 cm，动态俯角 48°–62° 平滑联动；
 * - 支持键盘平移、中键拖拽平移与 Space 一键复位，焦点自动钳制在棋盘范围内。
 */
UCLASS()
class TIREFLYCOMBATNAVIGATIONDEMO_API ATcnDemoCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	ATcnDemoCameraPawn();

	// ~Begin AActor Interface
	virtual void BeginPlay() override;
	// ~End AActor Interface

	/** 配置棋盘中心与半宽高（用于平移钳制与 Space 复位） */
	void ConfigureBoardBounds(const FVector& InBoardCenter, double InHalfWidth, double InHalfHeight);

	/** 复位到棋盘中心与默认俯角/距离 */
	void ResetCamera();

	/** 按屏幕方向（Right=+X, Up=-Y）平移相机 */
	void PanCameraScreen(double RightInput, double UpInput, double DeltaTime);

	/** 按世界 XY 增量直接平移相机（供中键拖屏使用） */
	void PanCameraWorld(const FVector2D& WorldDelta);

	/** 按滚轮增量缩放相机距离并同步动态俯角 */
	void ZoomCamera(double WheelSteps);

	/** 当前相机距焦点距离 */
	double GetCameraDistance() const { return CurrentDistance; }

	/** 当前相机俯角（正值度数，48–62） */
	double GetCameraPitchDeg() const { return CurrentPitchDeg; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Camera")
	double DefaultDistance = 1520.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Camera")
	double MinDistance = 680.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Camera")
	double MaxDistance = 2650.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Camera")
	double DefaultPitchDeg = 56.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Camera")
	double MinPitchDeg = 48.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Camera")
	double MaxPitchDeg = 62.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Camera")
	double BasePanSpeed = 1250.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Camera")
	double ZoomStepDistance = 160.0;

private:
	void ApplyCameraTransform();
	void ClampLocationToBounds();

	UPROPERTY(VisibleAnywhere, Category = "TcnDemo|Camera")
	TObjectPtr<USceneComponent> CameraRoot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "TcnDemo|Camera")
	TObjectPtr<USpringArmComponent> SpringArm = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "TcnDemo|Camera")
	TObjectPtr<UCameraComponent> CameraComp = nullptr;

	FVector BoardCenter = FVector::ZeroVector;
	double BoardHalfWidth = 1280.0;
	double BoardHalfHeight = 1024.0;
	double CurrentDistance = 1520.0;
	double CurrentPitchDeg = 56.0;
};

#pragma endregion

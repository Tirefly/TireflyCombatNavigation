// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Types/TcnNavTypes.h"
#include "TcnNavTuningDataAsset.generated.h"

#pragma region TuningDataAsset

/**
 * 导航避障调优参数资产（资产化配置，供关卡/模式热调复用）
 */
UCLASS(BlueprintType)
class TIREFLYCOMBATNAVIGATION_API UTcnNavTuningDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** 导航避障运行时调优参数集 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Tuning")
	FTcnNavTuningParams Tuning;

	//~ Begin UObject Interface
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
	//~ End UObject Interface
};

#pragma endregion

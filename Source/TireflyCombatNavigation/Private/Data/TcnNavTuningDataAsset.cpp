// Copyright Tirefly. All Rights Reserved.

#include "Data/TcnNavTuningDataAsset.h"

FPrimaryAssetId UTcnNavTuningDataAsset::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(FPrimaryAssetType(TEXT("TcnNavTuning")), GetFName());
}

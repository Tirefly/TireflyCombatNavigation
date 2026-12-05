// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "TcnHandles.generated.h"

#pragma region NavWorldHandle

/** 导航世界代际安全句柄（支持多实例底层扩展，值类型反射安全） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnNavWorldHandle
{
	GENERATED_BODY()

	uint32 Index = MAX_uint32;
	uint32 Generation = 0u;

	FORCEINLINE bool IsValid() const
	{
		return Index != MAX_uint32 && Generation != 0u;
	}

	FORCEINLINE void Reset()
	{
		Index = MAX_uint32;
		Generation = 0u;
	}

	FORCEINLINE bool operator==(const FTcnNavWorldHandle& Other) const
	{
		return Index == Other.Index && Generation == Other.Generation;
	}

	FORCEINLINE bool operator!=(const FTcnNavWorldHandle& Other) const
	{
		return !(*this == Other);
	}

	FORCEINLINE static FTcnNavWorldHandle Invalid()
	{
		return FTcnNavWorldHandle{};
	}
};

FORCEINLINE uint32 GetTypeHash(const FTcnNavWorldHandle& Handle)
{
	return HashCombine(::GetTypeHash(Handle.Index), ::GetTypeHash(Handle.Generation));
}

#pragma endregion

#pragma region UnitHandle

/** 导航单位代际安全句柄（脱离 AActor / UCharacterMovementComponent，值类型反射安全） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnUnitHandle
{
	GENERATED_BODY()

	uint32 Index = MAX_uint32;
	uint32 Generation = 0u;

	FORCEINLINE bool IsValid() const
	{
		return Index != MAX_uint32 && Generation != 0u;
	}

	FORCEINLINE void Reset()
	{
		Index = MAX_uint32;
		Generation = 0u;
	}

	FORCEINLINE bool operator==(const FTcnUnitHandle& Other) const
	{
		return Index == Other.Index && Generation == Other.Generation;
	}

	FORCEINLINE bool operator!=(const FTcnUnitHandle& Other) const
	{
		return !(*this == Other);
	}

	FORCEINLINE static FTcnUnitHandle Invalid()
	{
		return FTcnUnitHandle{};
	}
};

FORCEINLINE uint32 GetTypeHash(const FTcnUnitHandle& Handle)
{
	return HashCombine(::GetTypeHash(Handle.Index), ::GetTypeHash(Handle.Generation));
}

#pragma endregion

#pragma region DynamicWallHandle

/** 动态墙体代际安全句柄（值类型反射安全） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnDynamicWallHandle
{
	GENERATED_BODY()

	uint32 Index = MAX_uint32;
	uint32 Generation = 0u;

	FORCEINLINE bool IsValid() const
	{
		return Index != MAX_uint32 && Generation != 0u;
	}

	FORCEINLINE void Reset()
	{
		Index = MAX_uint32;
		Generation = 0u;
	}

	FORCEINLINE bool operator==(const FTcnDynamicWallHandle& Other) const
	{
		return Index == Other.Index && Generation == Other.Generation;
	}

	FORCEINLINE bool operator!=(const FTcnDynamicWallHandle& Other) const
	{
		return !(*this == Other);
	}

	FORCEINLINE static FTcnDynamicWallHandle Invalid()
	{
		return FTcnDynamicWallHandle{};
	}
};

FORCEINLINE uint32 GetTypeHash(const FTcnDynamicWallHandle& Handle)
{
	return HashCombine(::GetTypeHash(Handle.Index), ::GetTypeHash(Handle.Generation));
}

#pragma endregion

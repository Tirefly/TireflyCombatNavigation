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

	// 运行时身份参与值复制，不向蓝图公开可写槽位，也不写入资产。
	UPROPERTY(Transient)
	uint32 Index = MAX_uint32;
	UPROPERTY(Transient)
	uint32 Generation = 0u;

	// 导航实例身份，区分不同 UE 世界内相同编号的导航场地。
	UPROPERTY(Transient)
	int64 Scope = 0;

	FORCEINLINE bool IsValid() const
	{
		return Index != MAX_uint32 && Generation != 0u && Scope > 0;
	}

	FORCEINLINE void Reset()
	{
		Index = MAX_uint32;
		Generation = 0u;
		Scope = 0;
	}

	FORCEINLINE bool operator==(const FTcnNavWorldHandle& Other) const
	{
		return Index == Other.Index && Generation == Other.Generation && Scope == Other.Scope;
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
	const uint32 SlotHash = HashCombine(::GetTypeHash(Handle.Index), ::GetTypeHash(Handle.Generation));
	return HashCombine(SlotHash, ::GetTypeHash(Handle.Scope));
}

#pragma endregion

#pragma region UnitHandle

/** 导航单位代际安全句柄（脱离 AActor / UCharacterMovementComponent，值类型反射安全） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnUnitHandle
{
	GENERATED_BODY()

	// 运行时身份参与值复制，不向蓝图公开可写槽位，也不写入资产。
	UPROPERTY(Transient)
	uint32 Index = MAX_uint32;
	UPROPERTY(Transient)
	uint32 Generation = 0u;

	// 所属模拟身份，区分不同导航场地和同一场地的不同轮次。
	UPROPERTY(Transient)
	int64 Scope = 0;

	FORCEINLINE bool IsValid() const
	{
		return Index != MAX_uint32 && Generation != 0u && Scope > 0;
	}

	FORCEINLINE void Reset()
	{
		Index = MAX_uint32;
		Generation = 0u;
		Scope = 0;
	}

	FORCEINLINE bool operator==(const FTcnUnitHandle& Other) const
	{
		return Index == Other.Index && Generation == Other.Generation && Scope == Other.Scope;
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
	const uint32 SlotHash = HashCombine(::GetTypeHash(Handle.Index), ::GetTypeHash(Handle.Generation));
	return HashCombine(SlotHash, ::GetTypeHash(Handle.Scope));
}

#pragma endregion

#pragma region DynamicWallHandle

/** 动态墙体代际安全句柄（值类型反射安全） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnDynamicWallHandle
{
	GENERATED_BODY()

	// 运行时身份参与值复制，不向蓝图公开可写槽位，也不写入资产。
	UPROPERTY(Transient)
	uint32 Index = MAX_uint32;
	UPROPERTY(Transient)
	uint32 Generation = 0u;

	// 所属模拟身份，区分不同导航场地和同一场地的不同轮次。
	UPROPERTY(Transient)
	int64 Scope = 0;

	FORCEINLINE bool IsValid() const
	{
		return Index != MAX_uint32 && Generation != 0u && Scope > 0;
	}

	FORCEINLINE void Reset()
	{
		Index = MAX_uint32;
		Generation = 0u;
		Scope = 0;
	}

	FORCEINLINE bool operator==(const FTcnDynamicWallHandle& Other) const
	{
		return Index == Other.Index && Generation == Other.Generation && Scope == Other.Scope;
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
	const uint32 SlotHash = HashCombine(::GetTypeHash(Handle.Index), ::GetTypeHash(Handle.Generation));
	return HashCombine(SlotHash, ::GetTypeHash(Handle.Scope));
}

#pragma endregion

// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/TcnHandles.h"
#include "Types/TcnNavTypes.h"
#include "TcnDemoTypes.generated.h"

#pragma region DemoEnums

/** Demo 阵营枚举（严格隔离在 Demo 模块，核心导航模块零宿主词汇） */
UENUM(BlueprintType)
enum class ETcnDemoTeam : uint8
{
	Blue = 0 UMETA(DisplayName = "Blue"),
	Red UMETA(DisplayName = "Red"),
};

/** Demo 兵种枚举 */
UENUM(BlueprintType)
enum class ETcnDemoArchetype : uint8
{
	Tank = 0 UMETA(DisplayName = "Tank"),
	Melee UMETA(DisplayName = "Melee"),
	Ranged UMETA(DisplayName = "Ranged"),
};

/** Demo 仿真状态 */
UENUM(BlueprintType)
enum class ETcnDemoSimMode : uint8
{
	Setup = 0 UMETA(DisplayName = "Setup"),
	Running UMETA(DisplayName = "Running"),
	Paused UMETA(DisplayName = "Paused"),
	Finished UMETA(DisplayName = "Finished"),
};

/** Demo 6 大验收压测场景标识 */
UENUM(BlueprintType)
enum class ETcnDemoScenarioId : uint8
{
	Dense32v32 = 0 UMETA(DisplayName = "Dense 32v32"),
	Standard UMETA(DisplayName = "Standard"),
	SymmetricBypass UMETA(DisplayName = "Symmetric Bypass"),
	DeadlockEscape UMETA(DisplayName = "Deadlock Escape"),
	Corridor UMETA(DisplayName = "Corridor"),
	Wedge UMETA(DisplayName = "Wedge"),
};

/** Demo 单位指令类型（仅 Demo 宿主层使用） */
enum class ETcnDemoUnitOrder : uint8
{
	Idle = 0,
	Move,
	AttackMove,
	AttackTarget,
	Hold,
	Stop,
};

/** Demo 瞬态视觉特效类型 */
enum class ETcnDemoVfxKind : uint8
{
	MoveOrder = 0,
	AttackOrder,
	MeleeSwing,
	WallSpawn,
	KnockbackWave,
	MeleeLeap,
};

#pragma endregion

#pragma region DemoStructs

/** 单兵种可热调战斗属性（与 WebDemo 1:1 对齐，不含防御力） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATIONDEMO_API FTcnDemoUnitStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Stats", meta = (ClampMin = "1.0"))
	double MaxHp = 420.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Stats", meta = (ClampMin = "0.0"))
	double Damage = 42.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Stats", meta = (ClampMin = "0.0"))
	double AttackSpeed = 1.15;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Stats", meta = (ClampMin = "0.0"))
	double MoveSpeed = 285.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Stats", meta = (ClampMin = "10.0"))
	double AttackRange = 95.0;
};

/** 阵营三兵种属性集合 */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATIONDEMO_API FTcnDemoTeamStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Stats")
	FTcnDemoUnitStats Tank;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Stats")
	FTcnDemoUnitStats Melee;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Stats")
	FTcnDemoUnitStats Ranged;

	static FTcnDemoTeamStats MakeDefaults()
	{
		FTcnDemoTeamStats Out;
		Out.Tank.MaxHp = 850.0;
		Out.Tank.Damage = 28.0;
		Out.Tank.AttackSpeed = 0.75;
		Out.Tank.MoveSpeed = 245.0;
		Out.Tank.AttackRange = 100.0;

		Out.Melee.MaxHp = 420.0;
		Out.Melee.Damage = 42.0;
		Out.Melee.AttackSpeed = 1.15;
		Out.Melee.MoveSpeed = 285.0;
		Out.Melee.AttackRange = 95.0;

		Out.Ranged.MaxHp = 310.0;
		Out.Ranged.Damage = 34.0;
		Out.Ranged.AttackSpeed = 1.05;
		Out.Ranged.MoveSpeed = 270.0;
		Out.Ranged.AttackRange = 420.0;
		return Out;
	}

	FTcnDemoUnitStats& GetStats(ETcnDemoArchetype Arch)
	{
		switch (Arch)
		{
		case ETcnDemoArchetype::Tank:
			return Tank;
		case ETcnDemoArchetype::Ranged:
			return Ranged;
		case ETcnDemoArchetype::Melee:
		default:
			return Melee;
		}
	}

	const FTcnDemoUnitStats& GetStats(ETcnDemoArchetype Arch) const
	{
		switch (Arch)
		{
		case ETcnDemoArchetype::Tank:
			return Tank;
		case ETcnDemoArchetype::Ranged:
			return Ranged;
		case ETcnDemoArchetype::Melee:
		default:
			return Melee;
		}
	}
};

/** 静态障碍矩形（细栅格坐标闭区间 [MinX..MaxX] x [MinY..MaxY]） */
struct FTcnDemoObstacleRect
{
	int32 MinX = 0;
	int32 MinY = 0;
	int32 MaxX = 0;
	int32 MaxY = 0;
	FString Label;
};

/** 场景单位出生规格（局部棋盘坐标 0..2560 x 0..2048） */
struct FTcnDemoUnitSpawnSpec
{
	ETcnDemoTeam Team = ETcnDemoTeam::Blue;
	ETcnDemoArchetype Archetype = ETcnDemoArchetype::Melee;
	double LocalX = 0.0;
	double LocalY = 0.0;
};

/** 压测场景完整定义 */
struct FTcnDemoScenarioDef
{
	ETcnDemoScenarioId Id = ETcnDemoScenarioId::Dense32v32;
	FString DisplayName;
	FString Description;
	TArray<FTcnDemoObstacleRect> Obstacles;
	TArray<FTcnDemoUnitSpawnSpec> Units;
};

/** Demo 运行时单个单位记录 */
struct FTcnDemoUnitState
{
	int32 UnitId = 0;
	FTcnUnitHandle NavHandle;
	ETcnDemoTeam Team = ETcnDemoTeam::Blue;
	ETcnDemoArchetype Archetype = ETcnDemoArchetype::Melee;

	bool bAlive = true;
	bool bSelected = false;
	bool bIsAttackingStationary = false;
	bool bIsRanged = false;

	double MaxHp = 420.0;
	double Hp = 420.0;
	double MaxMana = 100.0;
	double Mana = 0.0;
	double Damage = 42.0;
	double AttackSpeed = 1.15;
	double MoveSpeed = 285.0;
	double AttackRange = 95.0;
	double AcquireRange = 600.0;
	double CollisionRadius = 31.0;
	int32 Priority = 3;
	int32 Tier = 1;
	double ProjectileSpeed = 0.0;

	double AttackCooldown = 0.0;
	double AttackAnimTimer = 0.0;
	double HitFlashTimer = 0.0;

	int32 TargetUnitId = INDEX_NONE;
	int32 PendingLeapTargetId = INDEX_NONE;
	ETcnDemoUnitOrder OrderType = ETcnDemoUnitOrder::Idle;
	double OrderGoalX = 0.0;
	double OrderGoalY = 0.0;

	int32 SkillCastCount = 0;
	FString LastEvent;
};

/** Demo 远程弹道记录 */
struct FTcnDemoProjectile
{
	int32 SourceUnitId = INDEX_NONE;
	int32 TargetUnitId = INDEX_NONE;
	ETcnDemoTeam Team = ETcnDemoTeam::Blue;
	FVector WorldPos = FVector::ZeroVector;
	FVector TargetWorldPos = FVector::ZeroVector;
	double Damage = 34.0;
	double Speed = 980.0;
	bool bAlive = true;
};

/** Demo 活跃动态技能墙表现元数据 */
struct FTcnDemoWallVisual
{
	FTcnDynamicWallHandle Handle;
	ETcnDemoTeam Team = ETcnDemoTeam::Blue;
	FVector WorldCenter = FVector::ZeroVector;
	double NormalAngleRad = 0.0;
	double Length = 200.0;
	double Thickness = 50.0;
	double Duration = 8.0;
	double Remaining = 8.0;
};

/** Demo 瞬态视觉特效记录 */
struct FTcnDemoVfxEvent
{
	ETcnDemoVfxKind Kind = ETcnDemoVfxKind::MoveOrder;
	ETcnDemoTeam Team = ETcnDemoTeam::Blue;
	FVector StartWorld = FVector::ZeroVector;
	FVector EndWorld = FVector::ZeroVector;
	double FacingRad = 0.0;
	double Range = 180.0;
	double Age = 0.0;
	double MaxAge = 0.4;
};

/** Demo 侧边栏 4 项可视化调试开关（Demo 内自绘，零 DeveloperTool 依赖） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATIONDEMO_API FTcnDemoDebugOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Debug")
	bool bShowPaths = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Debug")
	bool bShowReviewAxis = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Debug")
	bool bShowDynamicGrid = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TcnDemo|Debug")
	bool bShowSepVectors = false;
};

/** Demo 运行与技能指标快照 */
struct FTcnDemoMetrics
{
	int32 TankKnockbacks = 0;
	int32 KnockbackHits = 0;
	int32 MeleeLeaps = 0;
	int32 MeleeFallbackLeaps = 0;
	int32 RangedWalls = 0;
	int32 WallPushes = 0;
	double BlueDamageDealt = 0.0;
	double RedDamageDealt = 0.0;
};

#pragma endregion

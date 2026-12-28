// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/TcnConstants.h"
#include "Types/TcnHandles.h"
#include "TcnNavTypes.generated.h"

#pragma region Enums

/** 导航指令类型（纯空间导航语义，不含宿主战斗词汇） */
UENUM(BlueprintType)
enum class ETcnOrderType : uint8
{
	None = 0 UMETA(DisplayName = "None"),
	MoveToPoint UMETA(DisplayName = "Move To Point"),
	PursueTarget UMETA(DisplayName = "Pursue Target"),
	Hold UMETA(DisplayName = "Hold"),
};

/** 强制位移类型 */
UENUM(BlueprintType)
enum class ETcnForcedMotionKind : uint8
{
	None = 0 UMETA(DisplayName = "None"),
	Knockback UMETA(DisplayName = "Knockback"),
	LeapBehind UMETA(DisplayName = "Leap Behind"),
	WallPush UMETA(DisplayName = "Wall Push"),
};

/** 策略反转几何仲裁命中的阶段 */
UENUM(BlueprintType)
enum class ETcnRetargetStage : uint8
{
	None = 0 UMETA(DisplayName = "None"),
	InRangeRetainOrPreempt UMETA(DisplayName = "In-Range Retain Or Preempt"),
	ForwardLateralReachable UMETA(DisplayName = "Forward Or Lateral Reachable"),
	EscapeUnconstrained UMETA(DisplayName = "Escape Unconstrained"),
};

#pragma endregion

#pragma region GeometryAndConfig

/** 2D 轴对齐矩形（世界/局部坐标） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnRect2D
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation")
	double MinX = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation")
	double MinY = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation")
	double MaxX = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation")
	double MaxY = 0.0;
};

/** 2D 网格坐标（int32 定点索引） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnGridCoord
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation")
	int32 X = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation")
	int32 Y = 0;

	FORCEINLINE bool operator==(const FTcnGridCoord& Other) const
	{
		return X == Other.X && Y == Other.Y;
	}

	FORCEINLINE bool operator!=(const FTcnGridCoord& Other) const
	{
		return !(*this == Other);
	}
};

/** 运行时可热调导航避障参数（默认值对齐 JS 新基线） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnNavTuningParams
{
	GENERATED_BODY()

	/** 后退前复核最小等待窗口（秒），设为 0 可退化为纯 WC3 立即绕行 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Tuning", meta = (ClampMin = "0.0"))
	double MinWait = 1.0;

	/** 前/侧存在移动同协作组单位时的延等上限（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Tuning", meta = (ClampMin = "0.0"))
	double MaxWait = 1.5;

	/** bypassSide 侧向绕行承诺帧数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Tuning", meta = (ClampMin = "0"))
	int32 BypassLockFrames = 34;

	/** 局部 A* 后退步罚分（正交步=15） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Tuning", meta = (ClampMin = "0"))
	int32 BackPenalty = 14;

	/** 最近访问格环形缓冲回访罚分 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Tuning", meta = (ClampMin = "0"))
	int32 RevisitPenalty = 4;

	/** 路径切换粘性门槛（单位：标准正交步长） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Tuning", meta = (ClampMin = "0.0"))
	double PathSwitchMargin = 0.5;

	/** 同向移动同协作组单位跟速判定余弦阈值 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Tuning", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	double SameDirFollowDot = 0.55;

	/** 相对固定朝目标主轴的后退判定余弦阈值（同时供局部 A* 后退罚分复用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Tuning", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	double RetreatDotThreshold = -0.22;

	/** 等待期前向/侧向实达换目标节流间隔（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Tuning", meta = (ClampMin = "0.0"))
	double RetargetInterval = 0.15;

	/** 超时逃脱换目标独立节流间隔（秒，严禁与 RetargetInterval 共用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Tuning", meta = (ClampMin = "0.0"))
	double EscapeRetargetInterval = 0.15;
};

/** 导航世界初始化配置（纯内核局部空间配置） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnWorldConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World", meta = (ClampMin = "1.0"))
	double CellSize = TcnConstants::DefaultCellSize;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World", meta = (ClampMin = "1"))
	int32 GridWidth = TcnConstants::DefaultGridWidth;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World", meta = (ClampMin = "1"))
	int32 GridHeight = TcnConstants::DefaultGridHeight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World")
	double BoardOriginZ = 0.0;

	/** 确定性伪随机种子（>0 时生效，<=0 回退默认种子） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World")
	int32 RngSeed = static_cast<int32>(TcnConstants::DefaultRngSeed);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World")
	FTcnNavTuningParams Tuning;

	// 精确物理尺寸。零向量表示铺满网格，末格允许仅覆盖部分面积。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World")
	FVector2D PhysicalSize = FVector2D::ZeroVector;

	// 默认保留原局部寻路策略。开启后，仅在可复现的持续动态阻塞下补做完整占位寻路。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World",
		Meta = (DisplayName = "启用持续阻塞恢复", ToolTip = "持续两秒无法执行同一受阻路点后，用剩余预算尝试完整占位寻路"))
	bool bEnableStalledPathRecovery = false;
};

/** UE 导航世界创建参数（包含水平变换与 Recast 静态提供者配置） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnWorldInitParams
{
	GENERATED_BODY()

	/** 内核网格尺寸、随机种子与默认调优参数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World")
	FTcnWorldConfig Config;

	/** 局部 (0,0) 在世界中的位置，Z 作为基准地面高度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World")
	FVector BoardOrigin = FVector::ZeroVector;

	/** 是否启用 FTcnRecastNavProvider 从当前 UWorld 的 ARecastNavMesh 投影预缓存 2.5D 静态层 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World")
	bool bUseRecastNavMesh = true;

	/** Recast 逐格投影查询范围（ProjectPointToNavigation QueryExtent） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World")
	FVector RecastQueryExtent = FVector(16.0, 16.0, 500.0);

	// 局部 X 轴相对于世界 X 轴的 UE 水平角，单位为度。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|World")
	double BoardYawDegrees = 0.0;
};

#pragma endregion

#pragma region RequestsAndSnapshots

// 注册预检和实际登记共用的空间判定。
UENUM(BlueprintType)
enum class ETcnRegistrationResult : uint8
{
	RR_Success = 0 UMETA(DisplayName = "允许登记", ToolTip = "完整碰撞圆位于战场内"),
	RR_InvalidWorld = 1 UMETA(DisplayName = "世界失效", ToolTip = "导航世界不存在或已销毁"),
	RR_InvalidInput = 2 UMETA(DisplayName = "参数无效", ToolTip = "包含非有限数或无效半径"),
	RR_OutsideBounds = 3 UMETA(DisplayName = "碰撞圆越界", ToolTip = "指定位置无法容纳完整碰撞圆"),
};

/** 单位注册参数（纯导航属性，零宿主业务词汇） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnUnitSpawnParams
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit")
	double X = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit")
	double Y = 0.0;

	/** 初始朝向（弧度，子系统接收世界角，内核接收局部角） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit")
	double Facing = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit", meta = (ClampMin = "1.0"))
	double CollisionRadius = 32.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit", meta = (ClampMin = "0.0"))
	double MoveSpeed = 270.0;

	/** 目标接敌停步/几何仲裁距离（边缘到边缘） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit", meta = (ClampMin = "0.0"))
	double EngageRange = 100.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit", meta = (ClampMin = "0.01"))
	double TurnRate = 0.6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit")
	int32 Priority = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit", meta = (ClampMin = "0", ClampMax = "15"))
	int32 TurnTier = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit", meta = (ClampMin = "0", ClampMax = "4"))
	int32 SepTier = 1;

	/** 导航协作组 ID（0 = 无协作组，非零且相等表示同协作组） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit", meta = (ClampMin = "0"))
	int32 CooperationGroupId = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit")
	bool bHoldPosition = false;
};

/** 单位动态导航属性批量更新包 */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnUnitDynamicStats
{
	GENERATED_BODY()

	/** >= 0 时更新移动速度 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit")
	double MoveSpeed = -1.0;

	/** >= 0 时更新接敌停步距离（边缘到边缘） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit")
	double EngageRange = -1.0;

	/** 是否同步更新 HoldPosition 状态 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit")
	bool bUpdateHoldPosition = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Unit")
	bool bHoldPosition = false;
};

/** 编队指令参数 */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnGroupOrderParams
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Order")
	TArray<FTcnUnitHandle> Units;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Order")
	double GoalX = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Order")
	double GoalY = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Order")
	bool bPrewriteInitialVelocity = true;
};

/** 强制位移请求参数 */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnForcedMotionRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|ForcedMotion")
	ETcnForcedMotionKind Kind = ETcnForcedMotionKind::Knockback;

	/** 方向单位向量（Knockback 使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|ForcedMotion")
	double DirX = 1.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|ForcedMotion")
	double DirY = 0.0;

	/** 期望推进距离（世界单位） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|ForcedMotion", meta = (ClampMin = "0.0"))
	double Distance = 0.0;

	/** 持续时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|ForcedMotion", meta = (ClampMin = "0.01"))
	double Duration = 0.25;

	/** 抛物线拱高（世界单位，纯 2.5D 表现高度） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|ForcedMotion", meta = (ClampMin = "0.0"))
	double ArcHeight = 0.0;

	/** 参考目标句柄（LeapBehind 使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|ForcedMotion")
	FTcnUnitHandle ReferenceTarget;

	/** 跳背落点距参考目标背侧距离（世界单位） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|ForcedMotion", meta = (ClampMin = "0.0"))
	double BehindDistance = 64.0;
};

/** 动态 OBB 墙体生成参数 */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnDynamicWallParams
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|DynamicWall")
	double CenterX = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|DynamicWall")
	double CenterY = 0.0;

	/** 墙体法线方向（单位向量；内部自动归一化） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|DynamicWall")
	double NormalX = 1.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|DynamicWall")
	double NormalY = 0.0;

	/** 沿墙体切线方向的半长（世界单位） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|DynamicWall", meta = (ClampMin = "1.0"))
	double HalfLength = 128.0;

	/** 沿墙体法线方向的半厚（世界单位） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|DynamicWall", meta = (ClampMin = "1.0"))
	double HalfThickness = 24.0;

	/** 持续时间（秒；<= 0 表示常驻直至手动移除） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|DynamicWall")
	double Duration = 4.0;

	/** 施放者所属协作组 ID（用于中线推开偏置，0 = 无偏置） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|DynamicWall", meta = (ClampMin = "0"))
	int32 CooperationGroupId = 0;
};

/** 策略反转几何仲裁请求（宿主供合法候选集，内核做三阶段几何仲裁） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnRetargetRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Retarget")
	FTcnUnitHandle SelfHandle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Retarget")
	TArray<FTcnUnitHandle> CandidateHandles;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Retarget", meta = (ClampMin = "0.0"))
	double EngageRange = 100.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TireflyCombatNavigation|Retarget", meta = (ClampMin = "0.0"))
	double AcquireRange = 600.0;
};

/** 策略反转几何仲裁结果 */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnRetargetResult
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Retarget")
	FTcnUnitHandle SelectedHandle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Retarget")
	ETcnRetargetStage Stage = ETcnRetargetStage::None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Retarget")
	bool bChanged = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Retarget")
	bool bInEngageRange = false;
};

/** 单位只读导航快照（纯 30Hz 逻辑帧状态） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnUnitNavSnapshot
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	FTcnUnitHandle Handle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	double X = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	double Y = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	double Z = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	double Vx = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	double Vy = 0.0;

	/** 当前朝向（弧度） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	double Facing = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	double CollisionRadius = 0.0;

	/** 导航标志位（对应 TcnNavFlags） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	int32 NavFlags = static_cast<int32>(TcnNavFlags::None);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	bool bIsBypassing = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	int32 BypassSide = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	bool bInRetreatReview = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	bool bInForcedMotion = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Snapshot")
	ETcnForcedMotionKind ForcedMotionKind = ETcnForcedMotionKind::None;
};

/** 渲染帧平滑插值位姿（UE 世界坐标系，Z 含 2.5D 地表高度与强制位移拱高） */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnUnitInterpolatedPose
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Pose")
	FTcnUnitHandle Handle;

	/** 世界空间插值坐标 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Pose")
	FVector Location = FVector::ZeroVector;

	/** 最短弧插值后的 UE Yaw 角度（度） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Pose")
	double YawDegrees = 0.0;

	/** 当前逻辑速度矢量 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Pose")
	FVector Velocity = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Pose")
	bool bInForcedMotion = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Pose")
	bool bInRetreatReview = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Pose")
	bool bIsBypassing = false;
};

/** 导航世界红线与运行诊断统计 */
USTRUCT(BlueprintType)
struct TIREFLYCOMBATNAVIGATION_API FTcnWorldDiagnostics
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 FrameCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	double SimTime = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 ActiveUnitCount = 0;

	// 尚未转为实际单位的有效预留数。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 LandingReservationCount = 0;

	// 当前世界建场时是否明确开启持续阻塞恢复。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	bool bStalledPathRecoveryEnabled = false;

	// 本次模拟额外发起的真实占位寻路次数，重置模拟后清零。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 StalledPathRecoveryAttempts = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 ActiveWallCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 WallOverlapCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 GhostFootprintCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 NaNErrorCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 LandingAdjustmentCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 LocalAStarCalls = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 MacroAStarCalls = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 RetreatReviewTriggers = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 EscapeRetargetTriggers = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TireflyCombatNavigation|Diagnostics")
	int32 BypassSideFlipCount = 0;
};

#pragma endregion

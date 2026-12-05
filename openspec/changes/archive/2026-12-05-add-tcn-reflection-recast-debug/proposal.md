# Change: 新增 TireflyCombatNavigation（TCN）Phase 2 UE 反射壳、Recast 静态提供者与 PIE Debug 绘制

## Why

Phase 1（`add-tcn-core-kernel`）已完成 `TireflyCombatNavigation` 纯 C++ 确定性内核与 6 场景 3600 帧 AutomationTest 全绿验收。为让 UE5 关卡、Blueprint、后续 Phase 3 内置 3D Demo 以及 Phase 4 LAC SoloAS（UE 5.9）能够零胶水安全接入，Phase 2 需落地 Layer 2 UE 反射托管层、对接 `ARecastNavMesh` 的 2.5D 静态导航提供者，以及 Layer 3 PIE 实时 3D 调试绘制服务，同时严格守住 Q1–Q7 与 SoloAS UE 5.9 6 条反射红线。

## What Changes

- **原位反射化公共类型与资产配置**（`TireflyCombatNavigation/Public/Types/`、`Public/Data/`、`Public/Blueprint/`）：
  - 将 Phase 1 的代际句柄（`FTcnNavWorldHandle` / `FTcnUnitHandle` / `FTcnDynamicWallHandle`）、核心枚举与配置/请求/诊断结构体原位升级为 `USTRUCT(BlueprintType)` / `UENUM(BlueprintType)`，需蓝图读写的 `uint32` 字段调整为 `int32`。
  - 新增 `FTcnWorldInitParams`、`FTcnUnitInterpolatedPose`、`FTcnUnitDynamicStats` 等反射结构体。
  - 新增 `UTcnNavTuningDataAsset`（`UPrimaryDataAsset`）支持资产化热调配置。
  - 新增 `UTcnBlueprintLibrary` 提供句柄判空、相等比较与边缘碰撞距离计算等纯反射工具函数。
- **新增 UE 反射托管子系统与轻量同步组件**（`TireflyCombatNavigation/Public/Subsystem/`、`Public/Component/`）：
  - 新增 `UTcnNavSubsystem`（`UTickableWorldSubsystem`）：默认每 `UWorld` 自动提供主世界句柄（`GetDefaultWorldHandle`），底层支持 `CreateNavWorld` / `DestroyNavWorld` 多实例隔离；实现 30Hz 固定累加步进（`DeltaTime` 上限 0.1s）与渲染帧位置/最短角 Yaw 插值；在边界层统一完成 `BoardOrigin (X, Y)` 与内核局部坐标 `(0..W, 0..H)` 双向平移；暴露全套满足 SoloAS UE 5.9 6 条反射红线的 `UFUNCTION`（严禁返回 `const FStruct&`）与原生 `DECLARE_DYNAMIC_MULTICAST_DELEGATE_*` 事件。
  - 新增可选轻量 `UTcnNavSyncComponent`（`UActorComponent`）：挂载任意 `AActor` 后自动同步渲染插值位姿与朝向，并在 `EndPlay` 可选自动注销句柄。
- **新增 2.5D Recast 静态导航提供者**（`TireflyCombatNavigation/Public/StaticProvider/`）：
  - 新增 `FTcnRecastNavProvider` 实现 `ITcnStaticNavProvider`，仅使用公开 `NavigationSystem` API（`ProjectPointToNavigation`）逐格投影预缓存静态阻挡掩码与 2.5D `SurfaceHeightZ`，支持 `RefreshBounds` 局部包围盒刷新；无 `ARecastNavMesh` 时安全回退平地并告警；零 `DetourCrowd` 与 Detour 私有头依赖。
- **新增 PIE 实时 3D Debug 绘制服务与 Phase 2 自检测试**（`TireflyCombatNavigationDebug/`）：
  - 新增 `UTcnDebugDrawSubsystem`（DeveloperTool，Shipping 自动剥离），支持 CVar（`tcn.Debug.*`）与选项开关实时绘制细栅格占位、引用计数动态墙、3 层金字塔、青色复核圈与锁定主轴、强制位移预约落点与路径折线。
  - 新增 Phase 2 AutomationTest 覆盖多世界隔离、30Hz 累加插值、`BoardOrigin` 平移对称性、热调不重置 `ReviewSince`、`FTcnRecastNavProvider` 回退逻辑，并重跑 Phase 1 6 场景 3600 帧回归确保零回退。
- **明确不做（Phase 2 边界）**：
  - 不实现 `TireflyCombatNavigationDemo`（留 Phase 3）、不编写 LAC `Script/` SoloAS 业务接入（留 Phase 4）、不触碰 `Plugins/soloAS/`、不归档 `add-tcn-core-kernel`。

## Impact

- Affected specs: `tcn-reflection-types`, `tcn-nav-subsystem`, `tcn-recast-provider`, `tcn-debug-draw`（均为新增能力；`add-tcn-core-kernel` 暂保持活跃待后续统一归档）
- Affected code:
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Public/Types/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Public/Data/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Public/Blueprint/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Public/Subsystem/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Public/Component/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Public/StaticProvider/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Private/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigationDebug/Public/Draw/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigationDebug/Private/Draw/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigationDebug/Private/Tests/`

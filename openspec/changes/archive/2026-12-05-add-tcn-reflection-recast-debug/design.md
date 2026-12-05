## Context

Phase 1 已验证纯 C++ 确定性内核（`FTcnPathMap` / `FTcnPathfinder` / `FTcnNavWorld`）在 6 大压测场景 3600 帧下全部满足红线。Phase 2 需要为内核套上符合 UE 5.9 Blueprint 与 SoloAS 无痛调用要求的反射托管壳，并补齐 `ARecastNavMesh` 2.5D 静态层与 DeveloperTool Debug 3D 可视化。

## Goals / Non-Goals

- Goals:
  - 单一类型事实来源：原位反射化 Phase 1 公共句柄、枚举与配置结构体，零镜像 DTO 重复维护。
  - 100% 满足 SoloAS UE 5.9 6 条反射红线（全值类型代际句柄、全反射签名、禁返回 `const FStruct&`、原生动态多播委托、高频循环下沉 C++、热调不重置 `ReviewSince`）。
  - 保持内核局部坐标纯净：世界坐标 `BoardOrigin (X, Y)` 平移统一落在 Subsystem / Recast / DebugDraw 边界。
  - 纯公开 NavigationSystem API 落地 `FTcnRecastNavProvider`，支持单层 2.5D 高度采样与局部刷新。
  - 提供可分项开关的 PIE 实时 3D 调试绘制，Shipping 构建自动剥离。
- Non-Goals:
  - 不引入 `DetourCrowd` 或 Detour 私有头，不引入 Mass、GAS、GameplayMessageRouter 或任何宿主业务词汇。
  - 不实现 Phase 3 `TireflyCombatNavigationDemo` 或 Phase 4 LAC SoloAS 脚本接入。
  - 不触碰 `Plugins/soloAS/`。

## Decisions

### Decision 1: 原位升级 Phase 1 公共类型为 USTRUCT / UENUM
- **决策**：直接在 `TcnHandles.h` 与 `TcnNavTypes.h` 添加 `USTRUCT(BlueprintType)` / `UENUM(BlueprintType)` 与 `.generated.h`，将需蓝图读写的 `uint32` 字段（`CooperationGroupId`、`RngSeed`、`NavFlags`）改为 `int32`；代际句柄内部 `Index` / `Generation` 保持不直接暴露蓝图写权限，统一由 `UTcnBlueprintLibrary` 提供判空与比较函数。
- **理由**：避免维护两套几乎相同的结构体与转换胶水，保持与规格书 §8.4 及 SoloAS 样板代码命名一致。
- **风险与验证**：原位修改头文件会影响 Phase 1 内核与测试编译；落地后必须重跑 Phase 1 6 场景 3600 帧 AutomationTest 验证零回退。

### Decision 2: BoardOrigin (X, Y) 平移统一落在边界层
- **决策**：`FTcnNavWorld` / `FTcnPathMap` 内部继续以局部坐标 `[0, GridWidth * CellSize] x [0, GridHeight * CellSize]` 运行。`UTcnNavSubsystem` 为每个导航世界实例保存 `FVector BoardOrigin`（含 `X, Y, Z`）：所有外部世界坐标入参在边界减去 `BoardOrigin.XY`，所有输出位置加上 `BoardOrigin.XY`；`FTcnRecastNavProvider` 与 `UTcnDebugDrawSubsystem` 采用同一 `BoardOrigin` 变换。
- **理由**：Phase 1 纯内核数学公式零改动；远离世界原点的多棋盘实例仍享有局部原点最优浮点精度；天然支持多世界实例在关卡任意坐标并行摆放。

### Decision 3: FTcnRecastNavProvider 采用 ProjectPointToNavigation 逐格投影预缓存
- **决策**：初始化时通过 `UNavigationSystemV1::GetCurrent(World)` 与 `ProjectPointToNavigation(WorldPos, OutLoc, QueryExtent)` 对 `GridWidth x GridHeight` 格中心投影，缓存 `TArray<uint8> StaticBlockedMask` 与 `TArray<double> SurfaceHeightZ`；运行时 `IsStaticBlockedCell` 与 `SampleSurfaceHeightZ` 均为 O(1) 查表；提供 `RefreshBounds(const FBox& WorldBounds)` 仅重采样受影响栅格矩形。
- **理由**：零 Detour 私有头耦合，兼容 UE 5.9 升级；对于常规战场尺寸（如 80x64 = 5120 格），初始化预采样为毫秒级一次性开销，30Hz 运行期零引擎寻路查询开销。
- **回退策略**：当 `World` 无有效 `UNavigationSystemV1` 或无烘焙 `ARecastNavMesh` 时，输出 `Warning` 日志并回退为全可通行平地（高度 `BoardOrigin.Z`），保证空白测试关卡与无 NavMesh 场景稳定运行。

### Decision 4: 30Hz 累加步进、渲染帧插值与动态多播事件边界
- **决策**：
  - `UTcnNavSubsystem` 继承 `UTickableWorldSubsystem`，每世界实例维护 `Accumulator`（单帧 `DeltaTime` 钳制 `<= 0.1s`）、`bPaused`、以及 `TArray<FTcnUnitPoseSnapshot>`（`PrevPose` / `CurrPose`）。
  - 每次执行 `StepFixedFrame()` 前滚动 `PrevPose = CurrPose`，步进后采样最新 `CurrPose`；新注册单位或 `SetUnitPosition` 瞬移时同步 `PrevPose = CurrPose` 避免首帧/瞬移拉扯。
  - 渲染插值 `Alpha = FMath::Clamp(Accumulator / LogicDt, 0.0, 1.0)`：位置线性插值（`Lerp(Prev, Curr, Alpha)`），朝向采用最短弧角插值（`FMath::RadiansToDegrees` 输出 UE Yaw）。
  - 事件广播：在 `FTcnNavWorld` 内通过轻量 C++ 回调或帧末事件队列记录状态变化（复核进入/退出、强制位移完成、动态墙推开单位集合），由 `UTcnNavSubsystem` 在 `StepFixedFrame()` 结束后统一向 `OnUnitReviewStateChanged` / `OnForcedMotionFinished` / `OnDynamicWallUnitsDisplaced` 广播，避免在核心迭代中途被外部蓝图/AS 回调重入破坏数组迭代器。

### Decision 5: SoloAS UE 5.9 反射安全护栏
- **决策**：
  - 所有 `UFUNCTION` 严禁返回 `const FStruct&` 或 `TArray<...>&`，一律按值返回或 `bool + Out` 参数。
  - 不在 `UTcnNavSubsystem` / `UTcnNavSyncComponent` 内部缓存外部 `UFunction*` 指针（遵循 MEM-20261119-05，防范 SoloAS Full Reload GC 风险）。
  - `OnDynamicWallUnitsDisplaced` 等委托签名全部使用反射值类型结构体/数组，不依赖 `GameplayMessageRouter` 或 `GameplayTag`。

## Risks / Trade-offs

- **UHT 反射宏对头文件包含顺序敏感** → 为所有反射头文件规范添加 `#include "<File>.generated.h"` 作为最后一个 include，并在修改后先跑 `-projectfiles` 再 UBT 全量编译验证。
- **重入安全风险**：蓝图/SoloAS 在动态多播委托回调中可能立即调用 `UnregisterUnit` / `SetUnitTarget` / `AddDynamicWall` → 所有委托均在单帧 `StepFixedFrame()` 完整结束后按快照队列派发，杜绝步进中途修改活跃数组。
- **PIE 视觉验证无法靠无头命令行替代** → 确定性逻辑与回退行为用 AutomationTest 覆盖；PIE 3D Debug 绘制、RecastNavMesh 斜坡高度贴合与热调交互列入人工 PIE 验收清单。

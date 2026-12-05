# Change: 新增 TireflyCombatNavigation（TCN）Phase 1 纯 C++ 确定性战斗导航内核与 6 场景自检套件

## Why

LAC 项目需要面向大军团 3D 棋子战斗（含密集方阵冲阵、击退、跳背、动态筑墙与残局清场）的 30Hz 确定性连续空间导航与动态避障内核，且需以通用 UE5 插件 `TireflyCombatNavigation`（TCN）形态落地，做到零 DetourCrowd 依赖与零宿主业务词汇污染。当前插件已完成三模块空壳与 OpenSpec 初始化，Phase 1 需先完成纯 C++ 确定性内核、纯栅格静态提供者及 6 场景 3600 帧 UE AutomationTest 回归套件，在锁死全部数学与安全不变量红线后再进入 Phase 2–4 的反射壳、Demo 与 SoloAS 接入。

## What Changes

- **新增公共值类型与句柄**（`TireflyCombatNavigation/Public/Types/`）：常量与表（`TcnConstants.h`）、代际安全句柄（`FTcnNavWorldHandle` / `FTcnUnitHandle` / `FTcnDynamicWallHandle`）、可热调参数 `FTcnNavTuningParams`、配置与请求/结果结构体（`TcnNavTypes.h`）。
- **新增静态层抽象与纯栅格实现**（`TireflyCombatNavigation/Public/StaticProvider/`）：`ITcnStaticNavProvider` 接口与 `FTcnGridNavProvider`（2.5D 单层平地 + 静态矩形障碍，`RecastNavMesh` 版本留 Phase 2）。
- **新增纯 C++ 确定性内核**（`TireflyCombatNavigation/Public/Core/` 与 `Private/Core/`）：
  - `FTcnPathMap`：32-unit 细栅格、4 档离散 Footprint、`TArray<uint16> StaticRefCount` 引用计数动态墙、旋转 OBB 保守栅格化、3 层 2x2 静态金字塔与 `StampPyramidRect` 局部刷新、`IgnoreCount` RAII 守卫与 `QueryStamp` 去重。
  - `FTcnPathfinder`：宏观 Layer 0 静态金字塔 A* 与共线简化、局部 8 向 `int32` 定点 A*（15/21）、3-bit 联合防切角、1 格静态墙安全缓冲、`bypassSide` 侧向承诺、`backPenalty`、`revisitPenalty`、`forbidRetreat` 全走廊禁退（-0.5 格）、单帧预算与部分路径回溯。
  - `FTcnUnitRecord` / `FTcnNavWorld`：纯结构体数组 + FreeList 代际复用、`uint32 CooperationGroupId` 协作组、30Hz 六阶段主循环、确定性 32 位 xorshift 洗牌与指令预写初始推进速度、同车道正前方动静分流跟速、后退前复核状态机（`[minWait, maxWait]` + 前 4 步后退检测 + 解除复核清 `localPath`）、策略反转几何仲裁 `EvaluateRetargetCandidates`、强制位移起飞预约落点与落地兜底、动态墙冲突推开与路径失效、16 档 TurnTable + 奇偶帧 5 档 SepTable 分离力 + 余时消费、红线诊断统计。
- **新增 6 场景 3600 帧 UE AutomationTest 回归套件**（`TireflyCombatNavigationDebug/Private/Tests/`）：纯 C++ 移植 `presets.js` 6 场景与测试夹具战斗规则，验证全部红线不变量。
- **明确不做（Phase 1 边界）**：不包含 UE 反射壳（`UTcnNavSubsystem` 等）、`FTcnRecastNavProvider`、UMG、`TireflyCombatNavigationDemo`、SoloAS 接入；不触碰 `Plugins/soloAS/`。

## Impact

- Affected specs: `tcn-pathmap`, `tcn-pathfinder`, `tcn-nav-world`, `tcn-kernel-benchmark`（均为新增能力）
- Affected code:
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Public/Types/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Public/StaticProvider/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Public/Core/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Private/StaticProvider/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigation/Private/Core/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigationDebug/Private/Tests/`

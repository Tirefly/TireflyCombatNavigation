## Context

- 唯一设计来源：`LAC_3D_Unit_Navigation_Integrated_Spec.md`（v2.1 §2–§9）。
- 行为基准：`lac-nav-3d-demo/src/`（`constants.js`、`pathmap.js`、`pathfinder.js`、`simulation.js`、`presets.js`），6 大压测场景全绿。
- 硬约束（Q1–Q7）：不依赖 DetourCrowd；单层 2.5D；纯结构体数组 + 代际句柄脱离 `AActor`/`UCharacterMovementComponent`；核心模块零宿主业务词汇（无阵营/兵种/HP/法力/技能/仇恨）；默认单实例底层支持多实例；遵守 Tirefly Unreal C++ 规范（Tab 缩进、UTF-8 无 BOM、LF、`#pragma region` 仅头文件、`.cpp` 尽量 ≤300 行、Public/Private 分层）。

## Goals / Non-Goals

- Goals:
  - 100% 复现 JS 新基线全部导航、动态墙、强制位移、后退前复核与确定性不变量。
  - 在 `TireflyCombatNavigation` 中保持零宿主词汇，所有“阵营/血量/法力/技能/索敌策略”均隔离在测试夹具或未来宿主层。
  - 通过 `TireflyCombatNavigationDebug` 的 6 场景 × 3600 帧 UE AutomationTest 验证全部量化红线。
- Non-Goals:
  - Phase 1 不实现 `UTcnNavSubsystem`、`UTcnNavSyncComponent`、`UTcnNavTuningDataAsset`、`FTcnRecastNavProvider`、Debug 3D 绘制、`TireflyCombatNavigationDemo` 及 LAC SoloAS 接入。
  - 不引入 Mass 依赖，不修改 `Plugins/soloAS/`。

## Decisions

### Decision 1: 零宿主词汇下的协作关系表达（`uint32 CooperationGroupId`）
- **结论**：在 `FTcnUnitSpawnParams`、`FTcnUnitRecord` 与 `FTcnDynamicWallParams` 中引入纯导航概念 `uint32 CooperationGroupId = 0`（`0` 表示无协作组，非零且相等表示同协作组）。
- **覆盖行为**：
  1. `HandleSweepHits`：同协作组单位启用同车道跟速对齐、侧翼并排忽略、以及对正在礼让/复核短等队友的特殊分流；
  2. `HasMovingFrontOrSideCooperator`：后退前复核 `[MinWait, MaxWait]` 窗口内，检测前/侧邻域是否存在移动中的同协作组未站桩单位以决定是否延等；
  3. `ResolveDynamicWallPlacement`：当覆盖单位中心恰落在动态墙法线中线附近（`|projN| <= 1e-2`）时，同协作组向墙体背侧（`-1`）推开，非同协作组向正侧（`+1`）推开。
- **备选与否决**：仅靠 `ClusterId` 会在单位脱离编队后失效；热路径虚回调开销过大。

### Decision 2: 规格书文字与 JS 实测代码的 3 处数值差异对齐
- **结论**：以 JS 参考实现（6 场景全绿实测值）为准，显式登记以下 3 处对齐勘误：
  1. **击退射线步进**：采用 `16.0`（`simulation.js:910`），而非规格书 §6 文字 `12`；
  2. **局部 A* 后退惩罚阈值**：复用可热调 `Tuning.RetreatDotThreshold`（默认 `-0.22`，`pathfinder.js:374`），而非规格书 §4.2 写死 `-0.35`；
  3. **动态墙 OBB 保守边距**：采用 `padL = halfL + 0.25 * CellSize`、`padT = halfT + 0.32 * CellSize`（`pathmap.js:198-199`），而非规格书 §3.3 简述“半格”。

### Decision 3: 数值精度、容器与确定性策略
- **结论**：
  - 网格坐标与 A* 代价全用 `int32` 定点（正交 `15`、对角 `21`、`OctileHeuristic`），禁止浮点进入 A* 堆排序；
  - 连续运动层（位置、速度、朝向、分离力、强制位移、射程判定）使用 `double`，精确对齐 JS 64 位 `number` 与 UE5 `FVector2D`；
  - 全部实体存储采用紧凑 `TArray` + FreeList 代际复用，热路径按确定性索引顺序或确定性洗牌顺序遍历，严禁遍历 `TMap`/`TSet` 参与决策；
  - 移植 32 位 xorshift `FTcnDeterministicRng`（默认种子 `20261203`），保证同平台同种子逐帧结果完全一致。

### Decision 4: JS → C++ 移植映射与模块文件布局
- `TireflyCombatNavigation/Public/Types/`：
  - `TcnConstants.h`：`CELL_SIZE`、`WC3_SCALARS`、`TIER_FOOTPRINT`、`TURN_TABLE`、`SEP_TABLE`、`GetCollisionTier`
  - `TcnHandles.h`：`FTcnNavWorldHandle`、`FTcnUnitHandle`、`FTcnDynamicWallHandle`（全内联值类型，不加模块导出宏防 LNK2019）
  - `TcnNavTypes.h`：枚举与请求/结果/诊断结构体、`FTcnNavTuningParams`、`FTcnWorldConfig`
- `TireflyCombatNavigation/Public/StaticProvider/`：
  - `TcnStaticNavProvider.h`：`ITcnStaticNavProvider`（查询尺寸、CellSize、静态阻挡初始化、2.5D `SampleSurfaceHeightZ`）
  - `TcnGridNavProvider.h` + `Private/StaticProvider/TcnGridNavProvider.cpp`：纯栅格静态提供者
- `TireflyCombatNavigation/Public/Core/` + `Private/Core/`：
  - `TcnUnitRecord.h`：`FTcnFootprint`、`FTcnUnitRecord`、`FTcnClusterGroup`、`FTcnDeterministicRng`
  - `TcnPathMap.h/.cpp`：对应 `pathmap.js`
  - `TcnPathfinder.h/.cpp`：对应 `pathfinder.js`
  - `TcnNavWorld.h` + 按功能内聚拆分的 `Private/Core/TcnNavWorld_*.cpp`（`Lifecycle` / `Movement` / `RetreatReview` / `ForcedMotion` / `DynamicWall`，控制单文件 ≤300 行）
- `TireflyCombatNavigationDebug/Private/Tests/`：
  - `TcnBenchmarkScenarios.h/.cpp`：从 `presets.js` 移植的 6 场景纯 C++ 数据
  - `TcnBenchmarkHarness.h/.cpp`：测试夹具战斗规则（红蓝阵营、三兵种、普攻/弹道、满 100 蓝三技能）驱动 `FTcnNavWorld`
  - `TcnKernelBenchmarkTests.cpp`：UE `IMPLEMENT_SIMPLE_AUTOMATION_TEST` 6 场景 3600 帧与红线断言

### Decision 5: AutomationTest 运行入口
- **结论**：使用 UE `AutomationTest` 官方允许的命令行入口（经 `pwsh` 调用 `UnrealEditor-Cmd.exe <uproject> -ExecCmds="Automation RunTests TireflyCombatNavigation; Quit" -NullRHI -NoSplash -Unattended -NOSOUND`），自动捕获 6 场景全部红线指标并汇总结果表。

## Risks / Trade-offs

- **浮点跨平台微小差异** → Phase 1 锁死单平台 Win64 确定性与 JS 行为对齐；连续层使用 `double` 降低舍入误差，A* 路径决策保持纯 `int32` 定点。
- **Unity Build 匿名命名空间撞名** → `Private/` 下所有文件局部辅助函数一律加文件前缀，避免合并 TU 时 C2084 冲突。
- **测试夹具与内核职责混杂** → 严禁在 `TireflyCombatNavigation` 模块出现任何 `Team`/`Archetype`/`HP`/`Mana`/`Skill` 标识符，构建完成后通过 grep 自证零污染。

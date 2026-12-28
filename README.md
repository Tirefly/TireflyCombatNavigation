# TireflyCombatNavigation (TCN)

面向 Unreal Engine 5.9 的通用 **30Hz 确定性 2.5D 战斗导航、动态避障与强制位移插件**。

## 核心特性

- **纯 C++ 确定性内核**：核心模拟世界（`FTcnNavWorld` / `FTcnPathMap` / `FTcnPathfinder`）完全脱离 `AActor` 与 `UCharacterMovementComponent`，基于纯结构体数组与代际安全句柄运行，支持 30Hz 确定性步进、多档 Footprint、引用计数动态墙、局部 8 向定点 A*、后退前复核与强制位移。
- **可插拔静态导航层**：通过 `ITcnStaticNavProvider` 解耦静态地形与宏观寻路，内置纯栅格提供器（`FTcnGridNavProvider`）与单层 2.5D Recast 提供器（`FTcnRecastNavProvider`），不依赖 DetourCrowd。
- **零宿主业务耦合**：核心模块不含阵营、兵种、HP、技能等业务词汇；换目标等决策采用策略反转（宿主提供候选集，插件负责几何可达性仲裁）。
- **Blueprint 与 SoloAS 友好**：提供 `UTcnNavSubsystem`、`UTcnNavSyncComponent`、`UTcnNavTuningDataAsset` 与 `UTcnBlueprintLibrary`；所有公开反射接口采用值返回或 `bool + Out` 参数，兼容 Blueprint 与 SoloAS（UE 5.9）。
- **默认单实例 + 多实例就绪**：开箱提供默认主世界，同时支持 `CreateNavWorld` / `DestroyNavWorld` 多实例隔离。

## 模块结构

| 模块 | 类型 | 职责 |
| --- | --- | --- |
| `TireflyCombatNavigation` | Runtime | 确定性导航内核、静态导航提供器抽象（Grid / Recast）、子系统与同步组件、参数数据资产、蓝图库 |
| `TireflyCombatNavigationDebug` | DeveloperTool | PIE 调试绘制（`UTcnDebugDrawSubsystem`）、6 场景 3600 帧纯内核基准与子系统集成 AutomationTest（Shipping 剥离） |
| `TireflyCombatNavigationDemo` | Runtime | 零外部美术/脚本依赖的 3D 交互演练场（纯 C++ + Slate/UMG + BasicShapes/ISM），对应关卡 `Content/Map/L_TcnDemo.umap` |

## 目录概览

- `Source/`：三模块 C++ 源码与 `*.Build.cs`
- `Content/Map/`：演练与开发地图（`L_TcnDemo.umap`、`L_AutoTestDev.umap`、`DevMap.umap`）
- `Binaries/Win64/`：Win64 编辑器预编译产物（放行 `.dll`、`UnrealEditor.modules`、`UnrealEditor.uclasses`，忽略 `.pdb`）
- `Config/`：插件打包过滤配置（`FilterPlugin.ini`）
- `openspec/`：OpenSpec 规格契约与归档变更记录

## 导航空间与登记

- `FTcnWorldInitParams.BoardOrigin` 是局部网格最小角的世界位置，`BoardYawDegrees` 是局部 X 轴相对世界 X 轴的水平角，默认 0 度。以场地中心定位时，先将半宽、半高向量旋转到世界空间，再从中心减去该向量。
- `Config.PhysicalSize` 为实际宽高，单位为厘米。默认零向量沿用网格总尺寸。指定实际宽高时，各轴格数按实际长度除以 `CellSize` 向上取整。末格按剩余长度取中心。格数与实际尺寸不匹配时，`CreateNavWorld` 返回无效句柄。
- `NavLocalToWorld` 与 `NavWorldToLocal` 转换位置。局部 Z 相对于原点，方向和速度使用 `NavLocalVectorToWorld` 与 `NavWorldVectorToLocal`，只旋转不平移。
- `CheckUnitRegistration` 只检查参数和完整碰撞圆与外框的关系。`TryRegisterUnit` 同时输出句柄和拒绝原因。圆周可以贴边，越界时不会移动原位或写入占位。原有 `RegisterUnit` 使用相同检查，失败返回无效句柄。
- 子系统的登记参数、`SetUnitFacing`、移动目标、强制位移方向、动态墙及落点回调都使用世界空间。逻辑朝向 `Facing` 为弧度，插值位姿的 `YawDegrees` 为度。`TryGetLocalUnitSnapshot` 保留内核局部 XY、速度和朝向，Z 与世界快照同为绝对高度。

## 静态障碍与只读查询

- `AddStaticObstacle` 接收世界 XY 中心、矩形自身两轴全长和世界水平角（度），返回本世界的代际句柄。使用 `ReplaceStaticObstacle` 改变矩形，`RefreshStaticObstacle` 重建覆盖，`RemoveStaticObstacle` 仅撤去该层。无效参数、完全界外或无正面积覆盖时，新增失败，替换保留原状。只与矩形边线接触的格不计入覆盖。可用 `TryGetStaticObstacleCells` 读取实际覆盖。
- `GetGroundSource` 区分 Recast、指定平面和投影失败后的平面回退。部分投影成功时，未命中的格标记地形阻挡，格心 Z 仅作基准高度。地形发生变化后用 `RefreshStaticNavBounds` 按世界包围盒重采样。地形、矩形和动态墙分别累积阻挡。重置模拟时保留地形与静态矩形，清空动态墙、单位和预留。
- `TryGetNavCell` 按零基格号查询，`TryGetNavCellAtWorld` 按世界 XY 查询。界外返回失败，外框边线归入相邻内侧格，末格取实际覆盖范围的中心。`bPassable` 只看地形、静态障碍和动态墙，`bFree` 同时考虑单位与预留。两者只描述单个格子，多格单位仍由路径图按实际占位处理。
- `TryGetUnitPath` 返回指令目标、剩余宏观和局部路点及强制位移预留。位置均为世界坐标。只读查询不会申请路径、消耗搜索预算或改写占位。现有按格追加接口 `AddStaticObstacleRect` 继续生效，需单独移除或修改的矩形请用带句柄的入口。

## 未登记单位的落点

- `FTcnLandingQuery` 以厘米表示 `CollisionRadius` 和世界坐标 `DesiredLocation`。只用 XY 选点，返回位置的 Z 来自地面采样。碰撞按完整圆计算，边界、已有圆和障碍覆盖格允许相切。已预留强制移动落点的单位使用终点占位。
- 默认 `LM_Exact` 仅检查指定点。`LM_Nearby` 限制圆心与期望点的距离不超过 `SearchRadius`。`LM_Shorten` 只在 `DirectionOrigin` 至期望点的线段内缩距。这是落点检查，不能替代移动路径的通行判定。
- `QueryLanding` 只查不占，`ReserveLanding` 按实际调用顺序重新检查。调用方为同时有效的请求提供互异的正数 `RequestId`。凭据留在当前世界，`IsLandingReservationValid` 同时检查请求与凭据。按格查询中的 `LandingReservations` 表示未登记单位的预留。
- `CommitLanding` 按凭据记录的位置登记一次单位，传入的半径必须一致，朝向使用世界弧度。正确归属的凭据提交后即消费。错误归属不会释放他人的预留。`CancelLanding` 仅撤销未提交的申请。场地或占用变化导致冲突时，原预留失效，重置模拟也会清空未提交预留。每次操作从 `FTcnLandingResult` 读取成功标志与拒绝原因。

## 可选的持续阻塞恢复

`FTcnWorldConfig.bEnableStalledPathRecovery` 默认关闭。打开后，普通局部寻路仍沿用默认评分和格心判定。当同一单位持续两秒未移动，目标和首路点不变，且实际占位扫掠仍被同一驻定单位阻挡时，使用本帧剩余预算按实际占位补做一次寻路。没有新路径时保留原结果。每次重试后重新计时。可从 `GetWorldDiagnostics` 读取 `bStalledPathRecoveryEnabled` 和 `StalledPathRecoveryAttempts`。

## 复用与句柄隔离

- `ResetNavWorld` 保留场地身份、变换、尺寸、地面缓存、静态矩形和运行配置。每轮模拟有新的 `SimulationId`。单位、动态墙、集群、路径、预留、时钟余量、插值和未派发事件都随旧轮次失效。
- `GetNavWorldState` 返回只读快照。`ResetNavWorldWithResult` 同步返回 `Before`、`After` 和 `bSuccess`。需要跨帧延迟执行的操作应先保存场地句柄和对应的 `SimulationId`，执行前用 `IsSimulationCurrent` 复核。
- `IsUnitHandleValid` 等蓝图库函数仅判断值的结构。使用前需按所属世界调用 `IsUnitValidInWorld`、`IsDynamicWallValidInWorld` 或 `IsLandingValidInWorld`。落点提交还需原请求身份。运行时句柄不能作为持久化身份、随机种子或裁决顺序。
- 同步组件的 `IsBoundToNavUnit` 会查询实际存活状态。带旧上下文的解绑使用 `UnbindIfMatches`。无参 `UnbindFromNavUnit` 始终显式解除当前绑定。事件广播期间重置世界会停止派发余下旧事件。已经进入的多播调用中，各监听者操作场地前仍应检查句柄。

## 集成与免编译约定

本仓库设计为可独立复用、亦可通过 Git Submodule 挂载到宿主工程（如 `Plugins/Tirefly/TireflyCombatNavigation`）：

```bash
git submodule add https://github.com/Tirefly/TireflyCombatNavigation.git Plugins/Tirefly/TireflyCombatNavigation
git submodule update --init --recursive
```

- **免编译打开编辑器**：仓库已通过 `.gitignore` 白名单纳入 Win64 编辑器运行所需的 `.dll`、`UnrealEditor.modules` 与 `UnrealEditor.uclasses`，并在 `.gitattributes` 中禁止清单文件行尾归一化。未安装 C++ 工具链的协作者拉取后可直接打开编辑器。
- **符号文件说明**：体积较大的 `.pdb` 调试符号不入库，程序侧本地编译后自动生成。

## 验证

- **纯内核自动化基准**：在 UE 编辑器 Session Frontend 或命令行运行 `TireflyCombatNavigationDebug` 下的 `TcnKernelBenchmarkTests`（6 场景各 3600 帧）与 `TcnSubsystemIntegrationTests`。
- **3D 交互演练**：打开 `Content/Map/L_TcnDemo.umap` 并运行 PIE，验证 RTS 交互、HUD 控制与调试可视化。

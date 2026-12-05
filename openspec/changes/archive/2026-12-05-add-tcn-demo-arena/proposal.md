# Change: 新增 TireflyCombatNavigation（TCN）Phase 3 内置 3D 交互演示模块（TireflyCombatNavigationDemo）

## Why

Phase 1（`add-tcn-core-kernel`）与 Phase 2（`add-tcn-reflection-recast-debug`）已完成纯 C++ 确定性内核、UE5 反射壳、2.5D Recast 静态层与 9/9 AutomationTest 全绿验收。为让 LAC 团队与未来所有复用 TCN 插件的 UE5 项目获得零门槛、零资产依赖的直观 3D 体验与回归对照工具，Phase 3 需在 `TireflyCombatNavigationDemo` Runtime 模块中以纯 C++ + 程序化 Slate/UMG 100% 复刻 `lac-nav-3d-demo` 全部能力，并配套开箱即用的 `L_TcnDemo` 关卡。

## What Changes

- **新增 Demo 战场驱动与纯程序化 3D 渲染（`tcn-demo-arena`）**：
  - 新增 `FTcnDemoScenarioFactory`：100% 复刻 `presets.js` 的 6 大压测场景（`dense32v32` / `standard` / `symmetricBypass` / `deadlockEscape` / `corridor` / `wedge`）静态障碍与兵种站位。
  - 新增 `FTcnDemoCombatRules`：作为纯外部宿主调用 `UTcnNavSubsystem` 公共 API（`RegisterUnit` / `IssueGroupOrder` / `EvaluateRetargetCandidates` / `BeginForcedMotion` / `AddDynamicWall` / `ApplyTuningOverride` 等），实现红蓝三兵种（前排肉盾 / 近战输出 / 远程输出）血蓝、攻击/弹道、满 100 蓝三技能（肉盾扇形击退 300 / 近战跳背 / 远程正前方 50% 射程筑 200×50 动态墙 8s）、胜负判定与布阵态快照重置。
  - 新增 `ATcnDemoArenaActor`：纯程序化渲染战场地面与网格线、静态石柱障碍、三兵种差异化几何体（Engine `BasicShapes` + 动态材质实例/ISM）、脚底碰撞环/绿选中环/橙站桩环/青复核环、头顶血蓝条、能量墙升起淡出动画、远程弹道与技能特效；支持在 `L_TcnDemo` 中运行，也支持拖入任意空关卡独立运行。
- **新增纯 C++ 程序化 Slate/UMG HUD 与侧边栏（`tcn-demo-hud`）**：
  - 新增 `STcnDemoHudWidget`（纯 Slate 复合控件，零 `.uasset` 依赖）与轻量桥接控制器，1:1 复刻 WebDemo 顶部状态栏（模式徽章 / 红蓝存活 / 逻辑时间与帧数 / 技能与红线诊断指标）、底部选区详情栏、胜负横幅、以及右侧可折叠/滚动侧边栏：
    - 仿真控制（开始测试 / 暂停-继续 / 重置测试 / 单步 / 0.25x–4x 倍速滑块与快捷档位）；
    - 6 大场景一键切换载入与说明、红蓝三兵种动态添加单位、删除选中单位；
    - 6 项整合避障热调滑块（`MinWait` / `MaxWait` / `BypassLockFrames` / `BackPenalty` / `RevisitPenalty` / `PathSwitchMargin`，修改 `MinWait`/`MaxWait` 实时联动且绝不重置复核计时）+「恢复整合默认」与「退化纯 WC3 (`minWait=0`)」按钮；
    - 红蓝分阵营三兵种 5 项属性（HP / 攻击力 / 攻速 / 移速 / 攻击距离）实时编辑；
    - 4 项底层机制可视化调试复选框与状态环图例。
- **新增 WC3 经典俯视角 RTS 相机、输入控制与 `L_TcnDemo` 关卡（`tcn-demo-rts-controls`）**：
  - 新增 `ATcnDemoGameMode`、`ATcnDemoPlayerController`、`ATcnDemoCameraPawn` 与 `ATcnDemoHud`（负责绘制绿色拖拽框选矩形与挂载 Slate HUD）。
  - 100% 复刻 WC3 ~56° 俯视角相机（拉近放平至 48°、拉远抬升至 62°、距离 680–2650、WASD/方向键/中键拖屏、滚轮缩放、Space 复位镜头）与 RTS 操作（左键点选 / 拖拽框选 / Shift 加选 / 双击选同队同兵种；右键地面布阵调位或下达移动、右键敌方集火；A 键攻击移动、S 停止、H 原位停驻、ESC 取消）。
  - 在插件内容目录新建 `Plugins/Tirefly/TireflyCombatNavigation/Content/Map/L_TcnDemo.umap`（配置 `ATcnDemoGameMode`、基础光照与 `ATcnDemoArenaActor`），不动现有 `L_AutoTestDev.umap`。
- **新增 Demo 内置 4 项调试可视化自绘层（`tcn-demo-debug-overlay`）**：
  - 在 `ATcnDemoArenaActor` 内通过 `UTcnNavSubsystem::FindNavWorldNative` 只读读取内核状态，直接自绘局部 A* 绕行路径、后退复核锁定主轴、32-unit 动态占位细格与优先级分离力矢量，配色与 WebDemo 1:1 对齐，不依赖 `TireflyCombatNavigationDebug`（DeveloperTool）模块，Shipping 构建同样可用。
- **明确不做（Phase 3 边界）**：
  - 不向 `TireflyCombatNavigation` 核心模块引入任何宿主业务词汇（阵营/兵种/HP/MP/技能全部严格隔离在 `TireflyCombatNavigationDemo` 内）。
  - 不依赖 `Plugins/soloAS/` 或任何项目侧外部美术/蓝图/材质资产。
  - 不归档 Phase 1（`add-tcn-core-kernel`）与 Phase 2（`add-tcn-reflection-recast-debug`）提案。

## Impact

- Affected specs: `tcn-demo-arena`, `tcn-demo-hud`, `tcn-demo-rts-controls`, `tcn-demo-debug-overlay`（均为新增能力）
- Affected code:
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigationDemo/TireflyCombatNavigationDemo.Build.cs`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigationDemo/Public/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Source/TireflyCombatNavigationDemo/Private/`
  - `Plugins/Tirefly/TireflyCombatNavigation/Content/Map/L_TcnDemo.umap`

## Context

Phase 3 需要在 `TireflyCombatNavigationDemo`（Runtime 模块）中完整复刻参考仓库 `lac-nav-3d-demo` 的 3D 交互体验，既作为 TCN 能力的直观展示与参数调优沙盒，又作为外部宿主仅通过 TCN 公共 API 接入的标准参考样板。根据已确认决策（C13–C16）：
- UI 采用纯 C++ 程序化 Slate 实现，零 `.uasset` 依赖；
- 提供完整 `ATcnDemoGameMode` / `ATcnDemoPlayerController` / `ATcnDemoCameraPawn` / `ATcnDemoHud` 并新建 `L_TcnDemo.umap`，同时保证 `ATcnDemoArenaActor` 拖入任意空关卡可独立自举运行；
- 4 项可视化调试叠加层在 Demo 内通过 `UTcnNavSubsystem::FindNavWorldNative` 自绘，不依赖 DeveloperTool 模块；
- 保持 Phase 1/2 提案活跃，直接新建 `add-tcn-demo-arena`。

## Goals / Non-Goals

- Goals:
  - 100% 复刻 `lac-nav-3d-demo` 的 6 大场景、三兵种属性与技能规则、6 项热调滑块、WC3 俯视角相机与 RTS 操作、顶部/底部 HUD 与 4 项调试叠加层。
  - 严格遵守 Q4 边界隔离：所有阵营、兵种、血蓝、伤害、弹道与技能规则仅存在于 `TireflyCombatNavigationDemo`，核心 `TireflyCombatNavigation` 零修改或仅保持零宿主词汇。
  - 零外部美术/蓝图/WBP/SoloAS 依赖，全部网格采用 UE 内置 `/Engine/BasicShapes/*` 与程序化动态材质。
  - UBT 编译 `LegendAutoChessEditor Win64 Development` 零错零告警通过，并可在 UE5 编辑器 PIE 中完整验收。
- Non-Goals:
  - 不在核心模块中新增任何 Demo 专用分支或战斗属性。
  - 不复用或改动现有 `L_AutoTestDev.umap`。
  - 不在 Phase 3 编写 LAC 宿主侧 `Script/` SoloAS 接入代码（留 Phase 4）。

## Decisions

- Decision 1: 坐标系映射与尺度对齐
  - 保持 WebDemo `1 logic unit = 1 cm`（棋盘 `2560 × 2048 cm`，80×64 细格，每格 32 cm），`ATcnDemoArenaActor` 以自身世界位置为棋盘中心，`BoardOrigin = ActorLocation - FVector(1280, 1024, 0)`，内部使用 `bUseRecastNavMesh = false`（纯栅格模式，与 6 场景障碍 100% 精确一致），并关闭子系统自动 Tick，由 `ATcnDemoArenaActor::Tick` 按 `TimeScale`（0.25x–4x）累加器驱动 `UTcnNavSubsystem::StepNavWorldFixedFrame`（单帧上限 8 步，与 `main.js` 相同），确保暂停、倍速与单步精确可控。
  - Alternatives considered: 直接开启 Subsystem AutoTick → 无法独立支持 Demo 内的 0.25x–4x 倍速、暂停与单步调试，故由 ArenaActor 驱动固定步进。
- Decision 2: 纯 C++ 程序化 Slate HUD（`STcnDemoHudWidget`）
  - 直接使用 Slate（`SCompoundWidget` + `SSplitter`/`SHorizontalBox` + `SScrollBox` + `SSlider` + `SSpinBox` + `SComboBox` + `SCheckBox` + `SButton`）通过 `GEngine->GameViewport->AddViewportWidgetContent` 或 `APlayerController` 挂载，避免 UMG `UUserWidget` 缺少默认 WidgetTree 样式表的样板开销，且在任意空关卡拖入 `ATcnDemoArenaActor` 时也可自动探测本地玩家并挂载 HUD。
  - Alternatives considered: 程序化 `UUserWidget::WidgetTree` → 构造大量 UObject 控件且样式配置冗长；WBP 资产 → 引入二进制 `.uasset` 依赖，违背 C13。
- Decision 3: 程序化 3D 表现与单位池
  - 战场地面（`Plane`）、边界与中线（`DrawDebugLine` 或细长 Mesh）、静态障碍石柱（`Cube` + 顶盖）、三兵种组合体（肉盾：方胸甲+圆柱头盔+前盾+锤；近战：圆柱身+球头+长剑；远程：圆锥兜帽+球头+长枪，全部使用 `/Engine/BasicShapes/{Cube,Cylinder,Sphere,Cone}` 与统一基础材质实例化颜色）、脚底状态环（碰撞环/选中绿环/站桩橙环/复核青环）与动态能量墙（半透明升起淡出盒体）均在 `ATcnDemoArenaActor` 中集中管理，避免为 64 个单位频繁 Spawn/Destroy `AActor` 造成 GC 抖动。
  - 头顶血蓝条与 2D 绿框选框通过 `ATcnDemoHud::DrawHUD`（Canvas 投影）绘制，天然始终朝向相机、清晰锐利且零额外 3D WidgetComponent 开销。
- Decision 4: 4 项调试叠加层自绘与零 DeveloperTool 依赖
  - `ATcnDemoArenaActor` 通过 `UTcnNavSubsystem::FindNavWorldNative` 只读读取单位 `LocalPath`、`RetreatReview` 主轴、`Footprint` 占位矩形与 `SepX/SepY` 分离力，在渲染帧用 `DrawDebugLine` / `DrawDebugSolidBox` 按 WebDemo 配色绘制，完全独立于 `TireflyCombatNavigationDebug`。
- Decision 5: 新建 `L_TcnDemo.umap`
  - 优先通过已连接的 UE5 MCP（或编辑器 Python 脚本）创建包含定向光、天空光、大气雾、`ATcnDemoArenaActor` 且 `WorldSettings.DefaultGameMode = ATcnDemoGameMode` 的 `/TireflyCombatNavigation/Map/L_TcnDemo` 关卡；若编辑器未连接，则提供明确的一键创建指引并在验收清单中标注。

## Risks / Trade-offs

- Slate 鼠标穿透风险 → 仅右侧 360px 侧边栏与顶部/底部交互按钮拦截命中（`EVisibility::Visible`），主视口区域设为 `EVisibility::SelfHitTestInvisible`，确保 RTS 框选、点击、滚轮与中键拖屏零冲突。
- 64 单位 + 弹道 + 动态墙同屏绘制开销 → 单位与动态墙采用组件复用/按需增删，血蓝条与调试线直接走 Canvas / BatchLineRenderer，60fps 下开销极低。
- 模块新增 `InputCore` 私有依赖 → 属于 UE 引擎核心模块，不引入外部或 Editor 依赖，保持 Runtime / Shipping 兼容。

## Migration Plan

1. 更新 `TireflyCombatNavigationDemo.Build.cs`（补充 `InputCore` 私有依赖）。
2. 落地数据定义与场景工厂（`TcnDemoTypes.h`、`TcnDemoScenarioFactory.h/.cpp`）。
3. 落地战斗与技能规则驱动（`TcnDemoCombatRules.h/.cpp`）。
4. 落地程序化 3D 战场与 4 项调试自绘（`TcnDemoArenaActor.h/.cpp`）。
5. 落地 WC3 相机、PlayerController、Canvas HUD 与 GameMode（`TcnDemoCameraPawn` / `TcnDemoPlayerController` / `TcnDemoHud` / `TcnDemoGameMode`）。
6. 落地纯 C++ Slate HUD 与侧边栏（`STcnDemoHudWidget.h/.cpp`）。
7. UBT 编译 `LegendAutoChessEditor Win64 Development` 并通过 UE5 MCP 创建与保存 `L_TcnDemo.umap`。
8. 执行静态红线审计（核心模块零宿主词汇、零 SoloAS 依赖、代码格式规范）并交付 PIE 人工验收清单。

## Open Questions

- 无阻塞问题；所有 4 项架构取舍已由用户在 C13–C16 确认。

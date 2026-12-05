## 1. 模块依赖与基础数据定义
- [x] 1.1 更新 `TireflyCombatNavigationDemo.Build.cs`，在 `PrivateDependencyModuleNames` 中补充 `InputCore`（确保零 `TireflyCombatNavigationDebug`、零 `AngelscriptCode`、零宿主模块依赖）。
- [x] 1.2 新增 `Public/Demo/TcnDemoTypes.h`：定义 Demo 专用枚举（`ETcnDemoTeam`、`ETcnDemoArchetype`、`ETcnDemoSimMode`、`ETcnDemoScenarioId`）、三兵种属性表、单位状态结构、弹道/特效记录、调试开关结构与统计快照。

## 2. 6 大压测场景工厂与战斗技能规则层
- [x] 2.1 新增 `Public/Demo/TcnDemoScenarioFactory.h` 与 `Private/Demo/TcnDemoScenarioFactory.cpp`：100% 复刻 `presets.js` 的 6 大场景（`dense32v32` / `standard` / `symmetricBypass` / `deadlockEscape` / `corridor` / `wedge`）静态障碍与单位出生布局。
- [x] 2.2 新增 `Public/Demo/TcnDemoCombatRules.h` 与 `Private/Demo/TcnDemoCombatRules.cpp`：通过 `UTcnNavSubsystem` 公共 API 驱动建世界、注册/增删单位、布阵态调位与快照保存/重置、30Hz 确定性步进、三兵种普攻/弹道、满 100 蓝三技能（肉盾 ±60°/160 击退 300、近战 >500 跳背、远程前 50% 筑 200×50 动态墙 8s）、红蓝实时改属性、6 项热调同步与胜负判定。

## 3. 程序化 3D 战场渲染与 4 项调试叠加层自绘
- [x] 3.1 新增 `Public/Demo/TcnDemoArenaActor.h` 与 `Private/Demo/TcnDemoArenaActor.cpp`：纯程序化生成地面网格、边界/中线、静态石柱、三兵种差异化几何体（Engine `BasicShapes`）、动态材质颜色与受击闪白/攻击前倾、脚底状态环（碰撞/绿选中/橙站桩/青复核）、动态能量墙升起淡出、弹道球体与技能特效；支持在无 DemoGameMode 的空关卡拖入独立自举运行。
- [x] 3.2 在 `ATcnDemoArenaActor` 中实现 4 项调试叠加层自绘（通过 `UTcnNavSubsystem::FindNavWorldNative` 只读访问：局部 A* 路径、后退复核主轴、32-unit 动态占位细格、优先级分离力矢量）。

## 4. WC3 俯视角相机、RTS 操控与 Canvas HUD
- [x] 4.1 新增 `Public/Demo/TcnDemoCameraPawn.h/.cpp`：实现 WC3 经典俯视角相机（默认 56° 俯角、距离 1520、缩放 680–2650 动态俯角 48°–62°、棋盘范围钳制平移、Space 复位）。
- [x] 4.2 新增 `Public/Demo/TcnDemoPlayerController.h/.cpp` 与 `Public/Demo/TcnDemoHud.h/.cpp`：实现左键点选/绿色框选/Shift 加选/双击同队同兵种、右键布阵/移动/集火、A/S/H/ESC/Space/WASD/方向键/中键拖屏/滚轮缩放，以及 Canvas 头顶血蓝条与绿色选框绘制。
- [x] 4.3 新增 `Public/Demo/TcnDemoGameMode.h/.cpp`：装配默认 Pawn/Controller/HUD，并自动查找或生成 `ATcnDemoArenaActor`。

## 5. 纯 C++ 程序化 Slate HUD 与侧边栏
- [x] 5.1 新增 `Private/UI/STcnDemoHudWidget.h/.cpp`：实现顶部状态与指标栏、底部选区详情栏、胜负横幅、以及右侧滚动侧边栏（仿真控制/倍速/单步、6 场景切换与增删单位、6 项热调滑块与默认/纯 WC3 按钮、红蓝三兵种 5 项属性配置、4 项调试开关与图例）。
- [x] 5.2 将 `STcnDemoHudWidget` 接入 `ATcnDemoPlayerController` 与 `ATcnDemoArenaActor`（空关卡自举回退），确保鼠标命中穿透与交互无冲突。

## 6. 关卡搭建、编译验证与验收交付
- [x] 6.1 新建 `Plugins/Tirefly/TireflyCombatNavigation/Content/Map/L_TcnDemo.umap`（配置 `ATcnDemoGameMode`、定向光/天空光与 `ATcnDemoArenaActor`），确认不改动 `L_AutoTestDev.umap`。
- [x] 6.2 执行 UBT 编译 `LegendAutoChessEditor Win64 Development`，修复全部编译与链接问题至零错零告警。
- [x] 6.3 执行静态红线审计（核心模块零宿主词汇、零 SoloAS/外部美术资产依赖、Tab/UTF-8 无 BOM/LF、.cpp 无 `#pragma region`），并交付 PIE 人工验收清单。

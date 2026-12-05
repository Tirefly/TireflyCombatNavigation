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

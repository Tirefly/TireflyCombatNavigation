## 1. 原位反射化公共类型、配置资产与蓝图工具库
- [x] 1.1 原位升级 `TcnHandles.h` 与 `TcnNavTypes.h` 为 `USTRUCT(BlueprintType)` / `UENUM(BlueprintType)`，将蓝图可见 `uint32` 字段调整为 `int32` 并新增 `FTcnWorldInitParams`、`FTcnUnitInterpolatedPose`、`FTcnUnitDynamicStats`
- [x] 1.2 同步适配 Phase 1 内核与测试中受 `int32` 字段类型微调影响的调用点，确保零宿主词汇与零精度损失
- [x] 1.3 新增 `UTcnNavTuningDataAsset`（`Public/Data/TcnNavTuningDataAsset.h` & `Private/Data/TcnNavTuningDataAsset.cpp`）
- [x] 1.4 新增 `UTcnBlueprintLibrary`（`Public/Blueprint/TcnBlueprintLibrary.h` & `Private/Blueprint/TcnBlueprintLibrary.cpp`），提供句柄判空、比较、边缘距离计算等纯反射函数

## 2. 2.5D Recast 静态导航提供者
- [x] 2.1 在 `ITcnStaticNavProvider` 中按需补充局部包围盒刷新钩子或扩展接口（保持 `FTcnGridNavProvider` 向后兼容）
- [x] 2.2 实现 `FTcnRecastNavProvider`（`Public/StaticProvider/TcnRecastNavProvider.h` & `Private/StaticProvider/TcnRecastNavProvider.cpp`）：`ProjectPointToNavigation` 逐格预缓存 `StaticBlockedMask` 与 `SurfaceHeightZ`、`RefreshBounds` 局部刷新、无 NavMesh 安全回退平地并告警

## 3. UE 反射托管子系统、帧末事件队列与同步组件
- [x] 3.1 在 `FTcnNavWorld` 内补充轻量帧末事件缓冲（复核状态变更、强制位移完成、动态墙推开单位）与只读 Debug 状态查询接口，不引入 `UObject` 依赖
- [x] 3.2 实现 `UTcnNavSubsystem`（`Public/Subsystem/TcnNavSubsystem.h` & `Private/Subsystem/TcnNavSubsystem.cpp`）：多世界管理与默认主世界、30Hz 累加步进与渲染插值、`BoardOrigin` 边界平移、全套 SoloAS 6 红线兼容 `UFUNCTION`、原生 `DYNAMIC_MULTICAST_DELEGATE` 安全广播、热调双入口与 `ReviewSince` 保护
- [x] 3.3 实现 `UTcnNavSyncComponent`（`Public/Component/TcnNavSyncComponent.h` & `Private/Component/TcnNavSyncComponent.cpp`）：挂载自动同步插值位置与朝向、`EndPlay` 可选自动注销

## 4. PIE 实时 3D Debug 绘制与验证回归
- [x] 4.1 实现 `UTcnDebugDrawSubsystem` 与 CVar 开关（`TireflyCombatNavigationDebug/Public/Draw/TcnDebugDrawSubsystem.h` & `Private/Draw/TcnDebugDrawSubsystem.cpp`），支持占位格、动态墙、3 层金字塔、青色复核圈与锁定主轴、起飞预约落点与路径折线绘制
- [x] 4.2 新增 Phase 2 AutomationTest（`TcnPhase2SubsystemAndRecastTests.cpp`），覆盖多世界隔离、30Hz 累加插值、`BoardOrigin` 平移、热调不重置 `ReviewSince`、委托派发、`FTcnRecastNavProvider` 回退逻辑
- [x] 4.3 运行 `-projectfiles` 与 UBT 编译 `LegendAutoChessEditor Win64 Development`，执行反射红线静态审计（零 `const FStruct&` 返回、零宿主词汇、零 BOM/CRLF）
- [x] 4.4 重跑 Phase 1 6 场景 3600 帧 AutomationTest 与 Phase 2 新增 AutomationTest 确认全绿，并交付 PIE 人工验收清单

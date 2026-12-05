## 1. Public Types, Handles & Static Provider
- [x] 1.1 新增 `Public/Types/TcnConstants.h`、`TcnHandles.h`、`TcnNavTypes.h`（常量表、代际句柄、热调参数、指令/强制位移/动态墙/仲裁/诊断结构体）
- [x] 1.2 新增 `Public/StaticProvider/TcnStaticNavProvider.h` 与 `TcnGridNavProvider.h/.cpp`（2.5D 高度采样与纯栅格静态障碍）

## 2. Core PathMap & Pathfinder
- [x] 2.1 新增 `Public/Core/TcnUnitRecord.h`（`FTcnFootprint`、`FTcnUnitRecord`、`FTcnClusterGroup`、`FTcnDeterministicRng`）
- [x] 2.2 实现 `Public/Core/TcnPathMap.h` 与 `Private/Core/TcnPathMap.cpp`（细栅格、4 档 Footprint、引用计数动态墙、OBB 保守栅格化、3 层 2x2 金字塔局部刷新、扫掠去重与 `IgnoreCount` 守卫）
- [x] 2.3 实现 `Public/Core/TcnPathfinder.h` 与 `Private/Core/TcnPathfinder.cpp`（宏观 Layer 0 A* 与简化、局部 8 向 `int32` 定点 A*、3-bit 防切角、1 格静态墙缓冲、`bypassSide`/`backPenalty`/`revisitPenalty`/`forbidRetreat` 走廊禁退与预分配池）

## 3. Core NavWorld (30Hz 确定性主循环)
- [x] 3.1 实现 `Public/Core/TcnNavWorld.h` 与 `Private/Core/TcnNavWorld_Lifecycle.cpp`（世界初始化/重置、单位注册与半空阵亡即时释占、`IssueGroupOrder` 预写初始推进速度、`SetUnitTarget` 自动清缓存、热调更新不重置 `ReviewSince`）
- [x] 3.2 实现 `Private/Core/TcnNavWorld_RetreatReview.cpp`（前 4 步后退趋势检测、`[MinWait, MaxWait]` 后退前复核状态机、早退与净前进 >= 0.9 格解除复核清 `localPath`、策略反转几何仲裁 `EvaluateRetargetCandidates`）
- [x] 3.3 实现 `Private/Core/TcnNavWorld_Movement.cpp`（30Hz 六阶段步进、确定性洗牌、`StepCLrPath`、同车道动静分流跟速礼让、16 档 TurnTable、奇偶帧 5 档 SepTable 分离力、余时消费与诊断统计）
- [x] 3.4 实现 `Private/Core/TcnNavWorld_ForcedMotion.cpp` 与 `Private/Core/TcnNavWorld_DynamicWall.cpp`（射线撞墙截停、螺旋空位搜索、身后落点搜索、起飞预约落点、落地兜底、动态墙建/撤与法线推开及路径失效）

## 4. Debug Benchmark Tests & Verification
- [x] 4.1 在 `TireflyCombatNavigationDebug/Private/Tests/` 实现 `TcnBenchmarkScenarios.h/.cpp`、`TcnBenchmarkHarness.h/.cpp` 与 `TcnKernelBenchmarkTests.cpp`（6 场景纯 C++ 数据 + 3600 帧红线断言）
- [x] 4.2 静态检查：验证核心模块零宿主词汇污染、文件编码（UTF-8 无 BOM / LF / Tab）与 Tirefly 风格规范
- [x] 4.3 运行 `UnrealBuildTool -projectfiles` 并编译 `LegendAutoChessEditor Win64 Development` 通过
- [x] 4.4 通过 UE `AutomationTest` 命令行入口运行全部 6 场景 3600 帧并确认全部红线归零，整理红线结果表与剩余风险

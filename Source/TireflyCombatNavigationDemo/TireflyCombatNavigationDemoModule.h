// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"

/** TireflyCombatNavigationDemo 内置 3D 演示模块接口 */
class FTireflyCombatNavigationDemoModule : public IModuleInterface
{
public:
	// 模块启动回调
	virtual void StartupModule() override;

	// 模块关闭回调
	virtual void ShutdownModule() override;
};

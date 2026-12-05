// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"

/** TireflyCombatNavigation 核心运行时模块接口 */
class FTireflyCombatNavigationModule : public IModuleInterface
{
public:
	// 模块启动回调
	virtual void StartupModule() override;

	// 模块关闭回调
	virtual void ShutdownModule() override;
};

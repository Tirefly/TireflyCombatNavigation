// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"

/** TireflyCombatNavigationDebug 调试与自检模块接口 */
class FTireflyCombatNavigationDebugModule : public IModuleInterface
{
public:
	// 模块启动回调
	virtual void StartupModule() override;

	// 模块关闭回调
	virtual void ShutdownModule() override;
};

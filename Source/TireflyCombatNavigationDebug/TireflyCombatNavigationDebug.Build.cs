// Copyright Tirefly. All Rights Reserved.

using UnrealBuildTool;

public class TireflyCombatNavigationDebug : ModuleRules
{
	public TireflyCombatNavigationDebug(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"TireflyCombatNavigation"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
		});
	}
}

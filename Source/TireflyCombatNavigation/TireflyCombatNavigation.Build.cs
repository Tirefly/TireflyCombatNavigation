// Copyright Tirefly. All Rights Reserved.

using UnrealBuildTool;

public class TireflyCombatNavigation : ModuleRules
{
	public TireflyCombatNavigation(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"NavigationSystem"
		});
	}
}

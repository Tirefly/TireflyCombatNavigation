// Copyright Tirefly. All Rights Reserved.

using UnrealBuildTool;

public class TireflyCombatNavigationDemo : ModuleRules
{
	public TireflyCombatNavigationDemo(ReadOnlyTargetRules Target) : base(Target)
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
			"Slate",
			"SlateCore",
			"UMG",
			"InputCore"
		});
	}
}

// Copyright (c) 2026 Thomas Tenner. All Rights Reserved.

using UnrealBuildTool;

public class PathTextureGenerator : ModuleRules
{
	public PathTextureGenerator(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"UMG",
			"Slate",
			"SlateCore"
		});

		PrivateDependencyModuleNames.AddRange(new[]
		{
			"AppFramework",
			"AssetRegistry",
			"ContentBrowser",
			"InputCore",
			"RHI",
			"ToolMenus",
			"UnrealEd",
			"WorkspaceMenuStructure"
		});

		if (Target.Version.MajorVersion > 5 || Target.Version.MinorVersion >= 3)
		{
			PublicDependencyModuleNames.Add("FieldNotification");
		}
	}
}

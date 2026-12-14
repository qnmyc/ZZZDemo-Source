// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class REEL : ModuleRules
{
	public REEL(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        AddEngineThirdPartyPrivateStaticDependencies(Target, "OpenSSL");

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"GameplayMessageRuntime",
			"NetCore",
			"MotionWarping",
			"Niagara",
			"AIModule",
			"NavigationSystem",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"SlateCore",
			"Slate",
			"CommonUser",
			"CommonUI",
			"CommonInput",
			"ModularGameplay",
			"OnlineSubsystem",
			"OnlineSubsystemUtils"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { "Json" });
		SetupIrisSupport(Target);
		if (Target.bBuildEditor)
		{
			// Editor authors build locomotion graphs; source rendering stays a Pawn component.
			PrivateDependencyModuleNames.Add("UnrealEd");
            PrivateDependencyModuleNames.AddRange(new string[] { "BehaviorTreeEditor", "AIGraph" });
			PrivateDependencyModuleNames.AddRange(new string[] { "AssetTools", "AssetRegistry", "AnimGraph", "AnimGraphRuntime", "BlueprintGraph", "UMGEditor", "MeshDescription", "StaticMeshDescription" });
		}

		PublicIncludePaths.AddRange(new string[] {
			"REEL",
			"REEL/Variant_Platforming",
			"REEL/Variant_Platforming/Animation",
			"REEL/Variant_Combat",
			"REEL/Variant_Combat/AI",
			"REEL/Variant_Combat/Animation",
			"REEL/Variant_Combat/Gameplay",
			"REEL/Variant_Combat/Interfaces",
			"REEL/Variant_Combat/UI",
			"REEL/Variant_SideScrolling",
			"REEL/Variant_SideScrolling/AI",
			"REEL/Variant_SideScrolling/Gameplay",
			"REEL/Variant_SideScrolling/Interfaces",
			"REEL/Variant_SideScrolling/UI"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}

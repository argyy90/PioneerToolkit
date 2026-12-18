using UnrealBuildTool;

public class PioneerToolkit : ModuleRules
{
	public PioneerToolkit(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject",
			"Engine",
			"DeveloperSettings",
			"PhysicsCore",
			"InputCore",
			"GeometryCollectionEngine",
			"AnimGraphRuntime",
			"AssetRegistry",
			"NavigationSystem",
			"AIModule",
			"GameplayTasks",
			"SlateCore", "Slate", "UMG",
			"RenderCore", "RHI",
			"AbstractInstance",
			"CinematicCamera",
			"Foliage",
			"EnhancedInput",
			"NetCore",
			"GameplayTags",
			"Json", "JsonUtilities",
			"AkAudio" // Wwise: game sounds (easter egg)
		});

		PublicDependencyModuleNames.AddRange(new string[] { "DummyHeaders" });

		if (Target.Type == TargetRules.TargetType.Editor) {
			PublicDependencyModuleNames.AddRange(new string[] { "AnimGraph" });
		}
		PublicDependencyModuleNames.AddRange(new string[] { "FactoryGame", "SML" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Projects", "ApplicationCore" }); // ApplicationCore: clipboard (error report)
	}
}

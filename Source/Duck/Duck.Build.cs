using UnrealBuildTool;

public class Duck : ModuleRules
{
	public Duck(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Every player's computer builds the land from a seed. Windows would else calculate faster but differently from Linux.
		FPSemantics = FPSemanticsMode.Precise;
		RuntimeDependencies.Add("$(ProjectDir)/Config/Balance/*.ini", StagedFileType.UFS);

		PublicIncludePaths.AddRange(new string[]
		{
			ModuleDirectory
		});

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"AIModule",
			"NavigationSystem",
			"NetCore",
			"UMG",
			"Slate",
			"SlateCore",
			"Niagara"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"RenderCore",
			"RHI",
			"PhysicsCore",
			"ApplicationCore",
			"Networking",
			"Sockets",
			"ProceduralMeshComponent",
			"OnlineSubsystem",
			"OnlineSubsystemUtils"
		});
	}
}

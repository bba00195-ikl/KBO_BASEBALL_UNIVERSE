using UnrealBuildTool;

public class KBOBaseballUniverse : ModuleRules
{
	public KBOBaseballUniverse(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "KBUCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "AnimationCore", "UMG", "ImageCore", "Json" });
	}
}
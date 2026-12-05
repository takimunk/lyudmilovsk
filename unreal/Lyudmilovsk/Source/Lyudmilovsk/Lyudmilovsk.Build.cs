using UnrealBuildTool;

public class Lyudmilovsk : ModuleRules
{
	public Lyudmilovsk(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Json", "InputCore", "EnhancedInput", "LevelSequence", "MovieScene", "Slate", "SlateCore", "UMG", "WebBrowser", "MeshDescription", "StaticMeshDescription", "Landscape", "RHI", "RenderCore", "AudioMixer", "SignalProcessing", "AnimationCore", "ApplicationCore", "ProceduralMeshComponent", "AssetRegistry", "MediaAssets", "ImageWrapper", "ImageCore" });
		// UGameMapsSettings: the start-up front end swaps the default map (World/LyudFrontEnd.cpp)
		PrivateDependencyModuleNames.AddRange(new string[] { "EngineSettings" });
	}
}

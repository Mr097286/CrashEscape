using UnrealBuildTool;
public class CrashEscape : ModuleRules
{
    public CrashEscape(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "PhysicsCore", "InputCore", "AIModule", "NavigationSystem", "Slate", "SlateCore", "ProceduralMeshComponent" });
        PrivateDependencyModuleNames.Add("MoviePlayer");
        PrivateDependencyModuleNames.AddRange(new string[] { "RHI", "Water", "GeometryCore" });
        PrivateDependencyModuleNames.Add("Chaos");
        PrivateDependencyModuleNames.Add("Sockets");
        PrivateDependencyModuleNames.Add("AudioMixer");
        PrivateDependencyModuleNames.Add("AudioExtensions");
        PrivateDependencyModuleNames.Add("OnlineSubsystem");
        if (Target.Platform == UnrealTargetPlatform.Win64) PrivateDependencyModuleNames.Add("Steamworks");
        if (Target.bBuildEditor) PrivateDependencyModuleNames.Add("UnrealEd");
    }
}

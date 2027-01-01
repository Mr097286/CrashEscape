using UnrealBuildTool;

public class CrashEscapeBonnetTools : ModuleRules
{
    public CrashEscapeBonnetTools(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "MeshDescription", "StaticMeshDescription", "RenderCore", "PhysicsCore" });
    }
}

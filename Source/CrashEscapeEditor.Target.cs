using UnrealBuildTool;
public class CrashEscapeEditorTarget : TargetRules
{
    public CrashEscapeEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("CrashEscape");
    }
}

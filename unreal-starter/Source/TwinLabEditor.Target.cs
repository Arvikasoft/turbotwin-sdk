using UnrealBuildTool;

public class TwinLabEditorTarget : TargetRules
{
    public TwinLabEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("TwinLab");
    }
}

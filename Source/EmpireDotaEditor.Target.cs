using UnrealBuildTool;

public class EmpireDotaEditorTarget : TargetRules
{
    public EmpireDotaEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.AddRange(new[] { "EmpireDota", "EmpireDotaEditorTests" });
    }
}

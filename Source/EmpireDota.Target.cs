using UnrealBuildTool;

public class EmpireDotaTarget : TargetRules
{
    public EmpireDotaTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("EmpireDota");
    }
}

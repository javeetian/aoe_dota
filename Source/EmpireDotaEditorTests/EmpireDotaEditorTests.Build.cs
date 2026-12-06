using UnrealBuildTool;

public class EmpireDotaEditorTests : ModuleRules
{
    public EmpireDotaEditorTests(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp20;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd", "EmpireDota" });
    }
}

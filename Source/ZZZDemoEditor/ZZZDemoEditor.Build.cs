using UnrealBuildTool;
public class ZZZDemoEditor : ModuleRules
{
    public ZZZDemoEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new [] { "Core", "CoreUObject", "Engine", "REEL", "UnrealEd", "Slate", "SlateCore", "ToolMenus", "PropertyEditor", "InputCore", "Json", "JsonUtilities", "PythonScriptPlugin", "AdvancedPreviewScene", "RenderCore", "RHI" });
    }
}

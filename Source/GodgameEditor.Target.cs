using UnrealBuildTool;
public class GodgameEditorTarget : TargetRules
{
    public GodgameEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("Godgame");
    }
}

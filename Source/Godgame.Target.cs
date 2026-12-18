using UnrealBuildTool;
public class GodgameTarget : TargetRules
{
    public GodgameTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("Godgame");
    }
}

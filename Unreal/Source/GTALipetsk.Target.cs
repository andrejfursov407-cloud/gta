using UnrealBuildTool;
using System.Collections.Generic;
public class GTALipetskTarget : TargetRules {
    public GTALipetskTarget(TargetInfo Target) : base(Target) {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V5;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_5;
        ExtraModuleNames.Add("GTALipetsk");
    }
}

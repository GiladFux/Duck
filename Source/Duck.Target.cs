using UnrealBuildTool;
using System.Collections.Generic;

public class DuckTarget : TargetRules
{
	public DuckTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Duck");
	}
}

using UnrealBuildTool;
using System.Collections.Generic;

public class DuckEditorTarget : TargetRules
{
	public DuckEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Duck");
	}
}

"""Codex adapters for the Duck session inventory and shell guard."""
import json
from pathlib import Path
import re
import runpy
import sys

root = Path(__file__).resolve().parents[1]
event = json.load(sys.stdin)
name = event["hook_event_name"]
result = {"hookEventName": name}
if name == "SessionStart":
    counts = [f"{len(list((root / 'AssetsStaging' / folder).glob(pattern)))} {label}"
              for folder, pattern, label in [("Meshes", "*.glb", "meshes"),
                                              ("Audio", "*.wav", "sounds"),
                                              ("Textures/Icons", "*.png", "icons")]]
    result["additionalContext"] = ("Duck staging: " + ", ".join(counts) +
        ". Follow AGENTS.md; read HANDOFF.md only when needed. Verify Unreal via MCP and Blender via stdio before use.")
elif name == "PreToolUse":
    command = event["tool_input"]["command"].replace(chr(92), "/")
    patterns = runpy.run_path(str(root / ".agents/scripts/safety_guard.py"))["DANGEROUS_PATTERNS"]
    extra = [r"\b(?:Remove-Item|ri|del|erase|rmdir|rd|rm)\b[^\n;]*(?:Source/Duck|Content/Duck|Duck\.uproject)\b",
             r"\bgit\s+clean\s+-\w*d\w*f"]
    if any(re.search(pattern, command, re.I) for pattern in patterns + extra):
        result.update(permissionDecision="deny", permissionDecisionReason=
                      "Duck protects existing project work. Review the command and obtain explicit confirmation.")
print(json.dumps({"hookSpecificOutput": result}))

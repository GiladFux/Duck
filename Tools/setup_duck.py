"""Install machine-local Duck editor settings, preserving unrelated configuration."""
import argparse
import json
import os
import shlex
from pathlib import Path
import subprocess
import sys
import tomllib

root = Path(__file__).resolve().parents[1]
python = Path(sys.executable)
bridge = root / "Tools/blender/duck_mcp.py"
adapter = root / "Tools/duck_hooks.py"


def setup(folder, check):
    config = folder / "config.toml"
    hooks = folder / "hooks.json"
    original = config.read_text(encoding="utf-8-sig")
    old = 'command = "/home/gilad/.local/bin/blender-mcp"'
    replacement = f'command = {json.dumps(str(python))}\nargs = [{json.dumps(str(bridge))}]'
    updated = original.replace(old, replacement, 1) if os.name == "nt" else original
    settings = tomllib.loads(updated)
    blender = settings["mcp_servers"]["blender"]
    if os.name == "nt" and (blender["command"], blender.get("args")) != (str(python), [str(bridge)]):
        raise SystemExit("Unexpected Blender configuration. No changes made.")
    # An explicit shell handles the spaces in Program Files for both cmd and PowerShell.
    paths = [str(path).replace("'", "''") for path in (python, adapter)]
    command = f"""powershell.exe -NoProfile -NonInteractive -Command "& '{paths[0]}' '{paths[1]}'" """
    command = command.strip() if os.name == "nt" else shlex.join([str(python), "-B", str(adapter)])
    original_hooks = hooks.read_text(encoding="utf-8-sig") if hooks.exists() else "{}"
    data = json.loads(original_hooks)
    groups = data.setdefault("hooks", {})
    for event in ("SessionStart", "PreToolUse"):
        entry = {"hooks": [{"type": "command", "command": command, "timeout": 5}]}
        if event == "PreToolUse":
            entry["matcher"] = "^Bash$"
        found = False
        for group in groups.setdefault(event, []):
            if group.get("matcher") != entry.get("matcher"):
                continue
            for hook in group.get("hooks", []):
                if hook.get("type") == "command" and "Tools/duck_hooks.py" in hook.get("command", "").replace("\\", "/"):
                    hook["command"] = command
                    found = True
        if not found:
            groups[event].append(entry)
    if os.name == "nt":
        subprocess.run([str(python), str(bridge.with_name("test_duck_mcp.py"))], check=True, timeout=45)
    else:
        # Linux uses the desktop Blender add-on, independent of the Windows bridge.
        for event in ("SessionStart", "PreToolUse"):
            result = subprocess.run(shlex.split(command), check=True, timeout=5, text=True,
                                    input=json.dumps({"hook_event_name": event, "tool_input": {"command": "git status"}}),
                                    capture_output=True)
            if json.loads(result.stdout)["hookSpecificOutput"]["hookEventName"] != event:
                raise RuntimeError(f"Unexpected hook response for {event}")
    if check:
        print("Validated proposed settings. No files written.")
        return
    if original != updated:
        backup = folder / "config.toml.before-duck"
        if not backup.exists():
            backup.write_bytes(config.read_bytes())
        config.write_text(updated, encoding="utf-8")
    if data != json.loads(original_hooks):
        hooks.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    print("Duck settings installed. Reopen the project and review the two project hooks.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    setup(root / ".codex", parser.parse_args().check)

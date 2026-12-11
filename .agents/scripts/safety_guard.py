#!/usr/bin/env python3
"""PreToolUse hook: guards against accidental recursive deletion of Duck Source/Content."""
import json
import re
import sys


DANGEROUS_PATTERNS = [
    r"\brm\s+.*-[a-zA-Z]*r[a-zA-Z]*f.*\b(Source/Duck|Content/Duck|Duck\.uproject)\b",
    r"\brm\s+.*-[a-zA-Z]*f[a-zA-Z]*r.*\b(Source/Duck|Content/Duck|Duck\.uproject)\b",
    r"\bgit\s+reset\s+--hard\b",
    r"\bgit\s+clean\s+-[a-zA-Z]*f[a-zA-Z]*d",
]


def main():
    try:
        payload = json.loads(sys.stdin.read() or "{}")
    except Exception:
        print(json.dumps({"decision": "allow"}))
        return

    cmd = ""
    tool_call = payload.get("toolCall") or {}
    args = tool_call.get("args") or {}
    if isinstance(args, dict):
        cmd = str(args.get("CommandLine") or "")

    for pat in DANGEROUS_PATTERNS:
        if re.search(pat, cmd):
            print(json.dumps({
                "decision": "ask",
                "reason": "Protected Duck project files detected in destructive shell command. Confirm before proceeding."
            }))
            return

    print(json.dumps({"decision": "allow"}))


if __name__ == "__main__":
    main()

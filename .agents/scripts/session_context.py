#!/usr/bin/env python3
"""SessionStart hook: checks staged assets & live MCP ports to give the agent instant context."""
import json
import os
import socket
import sys
from pathlib import Path


def port_open(host: str, port: int, timeout: float = 0.25) -> bool:
    try:
        with socket.create_connection((host, port), timeout=timeout):
            return True
    except OSError:
        return False


def main():
    try:
        _ = json.loads(sys.stdin.read() or "{}")
    except Exception:
        pass

    root = Path(__file__).resolve().parents[2]
    ue_up = port_open("127.0.0.1", 8000)
    blender_up = port_open("127.0.0.1", 9876)

    meshes = len(list((root / "AssetsStaging" / "Meshes").glob("*.glb"))) if (root / "AssetsStaging" / "Meshes").exists() else 0
    sfx = len(list((root / "AssetsStaging" / "Audio").glob("*.wav"))) if (root / "AssetsStaging" / "Audio").exists() else 0
    icons = len(list((root / "AssetsStaging" / "Textures" / "Icons").glob("*.png"))) if (root / "AssetsStaging" / "Textures" / "Icons").exists() else 0

    msg = (
        f"[Duck Workspace Status] unreal-mcp (127.0.0.1:8000): {'ONLINE' if ue_up else 'OFFLINE'} | "
        f"blender-mcp (127.0.0.1:9876): {'ONLINE' if blender_up else 'OFFLINE (run ./Tools/blender/launch_blender_mcp.sh)'} | "
        f"Staged assets: {meshes} meshes, {sfx} SFX, {icons} icons. "
        f"Custom skills loaded from .agents/skills/."
    )
    print(json.dumps({
        "injectSteps": [
            {
                "systemMessage": {
                    "systemMessage": msg
                }
            }
        ]
    }))


if __name__ == "__main__":
    main()

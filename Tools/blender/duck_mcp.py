"""Duck Blender MCP: stdio frontend and one persistent background Blender per client."""
import contextlib
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import traceback

PREFIX = "DUCK_MCP_RESULT "
TOOLS = [
    {"name": name, "description": description,
     "inputSchema": {"type": "object", "additionalProperties": False,
                     "properties": {"code": {"type": "string"}} if code else {},
                     "required": ["code"] if code else []}}
    for name, description, code in [
        ("get_addon_status", "Identify the Duck background Blender backend.", False),
        ("get_scene_info", "Read the current scene and object types.", False),
        ("execute_blender_code", "Run trusted Python with bpy in the background scene. Print results. Save or export explicitly before disconnecting.", True),
    ]
]


def worker():
    import bpy
    namespace = {"bpy": bpy, "__name__": "__main__"}
    for line in sys.stdin:
        output = io.StringIO()
        try:
            request = json.loads(line)
            name = request["name"]
            scene = bpy.context.scene
            if name == "get_scene_info":
                value = {"scene": scene.name, "file": bpy.data.filepath,
                         "objects": [{"name": obj.name, "type": obj.type} for obj in scene.objects]}
            elif name == "get_addon_status":
                value = {"backend": "Duck stdio", "version": bpy.app.version_string,
                         "background": bpy.app.background, "pid": os.getpid()}
            elif name == "execute_blender_code":
                with contextlib.redirect_stdout(output):
                    exec(request["arguments"]["code"], namespace)
                value = output.getvalue() or "OK"
            else:
                raise ValueError("Unknown tool")
            result = {"content": [{"type": "text", "text": value if isinstance(value, str) else json.dumps(value)}]}
        except Exception:
            result = {"isError": True, "content": [{"type": "text", "text": output.getvalue() + traceback.format_exc()}]}
        print("\n" + PREFIX + json.dumps(result), flush=True)


def call(process, params):
    process.stdin.write(json.dumps(params) + "\n")
    process.stdin.flush()
    for line in process.stdout:
        if line.startswith(PREFIX):
            return json.loads(line[len(PREFIX):])
        # PowerShell can report blank protocol separators as NativeCommandError.
        if line.strip():
            sys.stderr.write(line)
    raise RuntimeError("Blender stopped unexpectedly")


def serve():
    executable = os.environ.get("BLENDER_BIN", r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe")
    script = Path(__file__).resolve()
    with subprocess.Popen([executable, "--background", "--factory-startup", "--python-exit-code", "1",
                           "--python", str(script), "--", "duck-worker"], cwd=script.parents[2],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
                          encoding="utf-8", errors="replace") as process:
        for line in sys.stdin:
            reply = {"jsonrpc": "2.0", "id": None}
            try:
                message = json.loads(line)
                if "id" not in message:
                    continue
                reply["id"] = message["id"]
                method = message["method"]
                params = message.get("params", {})
                if method == "initialize":
                    versions = ("2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05")
                    version = params.get("protocolVersion")
                    reply["result"] = {"protocolVersion": version if version in versions else versions[0],
                                       "capabilities": {"tools": {}},
                                       "serverInfo": {"name": "duck-blender", "version": "1.0"}}
                elif method == "tools/list":
                    reply["result"] = {"tools": TOOLS}
                elif method == "tools/call":
                    reply["result"] = call(process, params)
                elif method == "ping":
                    reply["result"] = {}
                else:
                    reply["error"] = {"code": -32601, "message": "Method not found"}
            except Exception as error:
                reply["error"] = {"code": -32603, "message": str(error)}
            print(json.dumps(reply), flush=True)
        process.stdin.close()
        process.stdout.read()


if __name__ == "__main__":
    if sys.argv[-1] == "duck-worker":
        worker()
    else:
        serve()

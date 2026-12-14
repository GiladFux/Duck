"""Run a fresh, disposable MCP client against Duck's Blender backend."""
import json
from pathlib import Path
import subprocess
import sys

with subprocess.Popen([sys.executable, str(Path(__file__).with_name("duck_mcp.py"))],
                      stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as proc:
    def send(method, params, request_id=None):
        msg = {"jsonrpc": "2.0", "method": method, "params": params}
        if request_id is not None:
            msg["id"] = request_id
        print(json.dumps(msg), file=proc.stdin, flush=True)
        if request_id is not None:
            reply = json.loads(proc.stdout.readline())
            assert reply["id"] == request_id and "result" in reply, reply
            assert not reply["result"].get("isError"), reply
            return reply["result"]

    print(send("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                              "clientInfo": {"name": "DuckQA", "version": "1"}}, 1))
    send("notifications/initialized", {})
    assert len(send("tools/list", {}, 2)["tools"]) == 3
    print(send("tools/call", {"name": "get_addon_status"}, 3))
    send("tools/call", {"name": "execute_blender_code", "arguments": {
        "code": "bpy.context.scene.name = 'DuckSmoke'"}}, 4)
    scene = json.loads(send("tools/call", {"name": "get_scene_info"}, 5)["content"][0]["text"])
    assert scene["scene"] == "DuckSmoke", scene
    print(scene)
    proc.stdin.close()
    assert proc.wait(timeout=15) == 0

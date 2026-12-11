"""Auto-start the BlenderMCP socket server on launch (127.0.0.1:9876)."""
import os
import addon_utils
import bpy


def _start_server():
    addon_utils.enable("blender_mcp", default_set=True, persistent=True)
    port = int(os.environ.get("BLENDER_PORT", "9876"))
    if hasattr(bpy.context.scene, "blendermcp_port"):
        bpy.context.scene.blendermcp_port = port
    try:
        bpy.ops.blendermcp.start_server()
        print(f"[Duck] BlenderMCP server started on 127.0.0.1:{port}", flush=True)
    except Exception as exc:
        print(f"[Duck] Failed to auto-start BlenderMCP server: {exc}", flush=True)
    return None


# Use a short timer so Blender finishes UI/scene initialization before binding the socket.
bpy.app.timers.register(_start_server, first_interval=0.5)

#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BLENDER_BIN="${BLENDER_BIN:-$HOME/.local/bin/blender}"

if [[ ! -x "$BLENDER_BIN" ]]; then
  BLENDER_BIN="$(command -v blender || true)"
fi

if [[ -z "$BLENDER_BIN" ]]; then
  echo "Error: blender not found. Expected at $HOME/.local/bin/blender" >&2
  exit 1
fi

export BLENDER_PORT="${BLENDER_PORT:-9876}"
echo "Launching Blender with BlenderMCP auto-started on 127.0.0.1:${BLENDER_PORT}..."
exec "$BLENDER_BIN" --python "$SCRIPT_DIR/start_blender_mcp_server.py" "$@"

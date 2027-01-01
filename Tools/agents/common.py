"""Helpers shared by the hub and its pipelines."""
import json
import os
import signal
import subprocess
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LOCK = threading.RLock()


class HubError(Exception):
    """A problem the person can fix; shown on the page as is."""


def run(args, cwd=None, timeout=30):
    return subprocess.run([str(a) for a in args], cwd=cwd or ROOT, capture_output=True, text=True,
                          errors="replace", timeout=timeout)


def git(*args, cwd=None, timeout=30):
    return run(["git", "--no-optional-locks", *args], cwd, timeout)


def clip(value, size=4000):
    text = value if isinstance(value, str) else json.dumps(value, ensure_ascii=False)
    return text if len(text) <= size else text[:size] + " …"


def write_json(path, data):
    temp = path.with_suffix(".tmp")
    temp.write_text(json.dumps(data, indent=1))
    temp.replace(path)


def changed_files(folder):
    try:
        parts = git("status", "--porcelain", "-z", "--untracked-files=all", cwd=folder).stdout.split("\0")
    except subprocess.TimeoutExpired:
        return []
    files, skip = [], False
    for part in parts:
        if skip or not part:
            skip = False
            continue
        files.append(part[3:])
        skip = part[0] in "RC"
    return files


def proc_start(pid):
    """Kernel start time, so a recycled pid is never mistaken for our process."""
    try:
        fields = Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
        return None if fields[0] == "Z" else fields[19]
    except (OSError, IndexError):
        return None


def spawn(argv, **options):
    """Start a process in its own group, so it outlives the hub and can be stopped as a whole."""
    flags = ({"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt"
             else {"start_new_session": True})
    return subprocess.Popen(argv, env=child_env(), **flags, **options)


def stop_tree(pid):
    if os.name == "nt":
        run(["taskkill", "/PID", pid, "/T", "/F"])
        return
    try:
        os.killpg(pid, signal.SIGTERM)
    except ProcessLookupError:
        return

    def finish():
        time.sleep(6)
        try:
            os.killpg(pid, signal.SIGKILL)
        except (ProcessLookupError, PermissionError):
            pass
    threading.Thread(target=finish, daemon=True).start()


def child_env():
    return {k: v for k, v in os.environ.items() if not k.startswith(("CLAUDECODE", "CLAUDE_CODE_"))}

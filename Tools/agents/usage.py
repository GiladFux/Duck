"""How much of each AI plan is used, as percentages. Asks each tool's own status command; no model runs, so no tokens."""
import json
import re
import subprocess
import threading

from common import child_env, run

claude_allowed = True


def claude(exe, cwd):
    """`/usage` is answered by the CLI itself. If a future version ever sends it to a model, stop asking."""
    global claude_allowed
    if not claude_allowed:
        return None
    result = subprocess.run([exe, "-p", "/usage", "--safe-mode", "--tools", "", "--no-session-persistence", "--output-format", "json"],
                            stdin=subprocess.DEVNULL, capture_output=True, text=True, cwd=cwd, timeout=40, env=child_env())
    report = json.loads(result.stdout)
    spent = report.get("usage") or {}
    if report.get("num_turns") or report.get("total_cost_usd") or spent.get("output_tokens"):
        claude_allowed = False
        print("Claude usage checks are off: this version of Claude Code spends tokens on them.", flush=True)
        return None
    found = {"5h": re.search(r"Current session: (\d+)% used", report["result"]),
             "week": re.search(r"Current week \(all models\): (\d+)% used", report["result"])}
    return {name: int(match[1]) for name, match in found.items() if match}


def codex(exe, cwd):
    """Ask Codex's local app server for the account's limits."""
    process = subprocess.Popen([exe, "app-server"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                               stderr=subprocess.DEVNULL, text=True, cwd=cwd, env=child_env())
    timer = threading.Timer(30, process.kill)
    timer.start()

    def send(**message):
        process.stdin.write(json.dumps(message) + "\n")
        process.stdin.flush()

    try:
        send(id=1, method="initialize", params={"clientInfo": {"name": "duck-agent-hub", "version": "1"}})
        for line in process.stdout:
            message = json.loads(line)
            if message.get("id") == 1:
                send(method="initialized")
                send(id=2, method="account/rateLimits/read")
            elif message.get("id") == 2:
                limits = message["result"]["rateLimits"]
                windows = [w for w in (limits.get("primary"), limits.get("secondary")) if w]
                return {"5h" if w["windowDurationMins"] <= 300 else "week": round(w["usedPercent"]) for w in windows}
        return None
    finally:
        timer.cancel()
        process.kill()
        process.communicate()


def gemini(exe, cwd):
    report = json.loads(run([exe, "usage", "--json"], cwd, timeout=40).stdout)
    group = next(g for g in report["command"]["data"]["groups"] if "gemini" in g["name"].lower())
    used = {b.get("window"): round(100 * (1 - b["remaining_fraction"])) for b in group["buckets"]
            if b.get("remaining_fraction") is not None}
    return {name: used[window] for name, window in (("5h", "5h"), ("week", "weekly")) if window in used}


READERS = {"claude": claude, "codex": codex, "gemini": gemini}

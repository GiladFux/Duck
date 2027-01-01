"""Run host and guest DuckEditor -game processes after building the Development editor.

One pair covers the lobby, start rules, shared gold, revive, restart and the host leaving. Another covers joining mid-run.
A third starts both players on the title and covers typing an address, a failed join and LAN discovery.
A fourth joins in Duck Haven, uses every station there and travels with the host.
The last two take jump pads and throw Comet Punch as a guest with a slow connection."""
import json
import math
import re
import socket
import sys
import subprocess
import time
import uuid
from concurrent.futures import ThreadPoolExecutor

from duck_platform import HOST
from highlands import PROJECT, ROOT, scan_log, unreal_env


SOAK_SECONDS = 300


def launch(directory, port, host, scenario="run"):
    role = "host" if host else "client"
    editor = HOST.editor
    url = "/Game/Duck/Maps/L_DuckArena?listen" if host else f"127.0.0.1:{port}"
    args = [editor, PROJECT, url, "-game", "-nullrhi", "-nosound", "-unattended", "-nosplash",
            "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False",
            "-multihome=127.0.0.1", "-DuckCoopQA", "-ExecCmds=t.MaxFPS 60,Duck.CoopQA", "-ForceLogFlush",
            f"-Abslog={directory / (role + '.log')}"]
    if scenario == "late":
        args.append("-DuckCoopLate")
    if scenario == "pads":
        args.extend(["-DuckCoopPads", "-PktLag=45", "-PktLagVariance=10"])
    if scenario == "punch":
        args.extend(["-DuckCoopPunch", "-PktLag=45", "-PktLagVariance=10"])
    if scenario == "bosses":
        args.append("-DuckCoopBosses")
    if scenario == "soak":
        # As fast as it can, so that a frame that takes longer and longer shows.
        args = [str(arg).replace("t.MaxFPS 60", "t.MaxFPS 0") if host else arg for arg in args]
        args.extend(["-DuckCoopSoak", f"-DuckSoak={SOAK_SECONDS}", "-PktLag=45", "-PktLagVariance=10"])
        if host:
            # With sound, which nobody hears: the game is mute while another window is in front.
            args.remove("-nosound")
            args[args.index("-nullrhi")] = "-RenderOffscreen"
            args.extend(["-windowed", "-ResX=1280", "-ResY=720"])
    if scenario == "visuals":
        args[args.index("-nullrhi")] = "-RenderOffscreen"
        args.extend(["-DuckCoopVisuals", "-windowed", "-ResX=1280", "-ResY=720"])
    if scenario == "haven":
        args[args.index("-nullrhi")] = "-RenderOffscreen"
        args.extend(["-DuckCoopHaven", "-windowed", "-ResX=1280", "-ResY=720"])
    if scenario == "menu":
        # Both sides start on the title, draw their real screens and connect through the menus.
        args[2] = "/Game/Duck/Maps/L_DuckArena"
        args[args.index("-nullrhi")] = "-RenderOffscreen"
        args.remove("-multihome=127.0.0.1")  # Discovery hands out the LAN address
        args.extend(["-DuckCoopMenu", f"-DuckCoopPort={port}", "-windowed", "-ResX=1280", "-ResY=720"])
    if host:
        args.extend([f"-port={port}", "-DuckCoopHost"])
    with (directory / f"{role}.console.log").open("w") as console:
        return subprocess.Popen(args, cwd=ROOT, env=unreal_env(directory), stdout=console, stderr=subprocess.STDOUT)


def inspect(log):
    content = log.read_text(errors="replace")
    records = re.findall(r"DuckCoop (\w+) seed=(\d+) max_health=([\d.-]+) speed=([\d.-]+) power=([\d.-]+)", content)
    findings = scan_log(log)
    findings["issues"].extend(line for line in content.splitlines()
                              if "LogNetPackageMap:" in line and "NOT Supported" in line
                              and "GameplayEffect /Engine/Transient." not in line)
    return {**findings, "complete": "DuckCoop PASS" in content,
            "records": {step: [int(seed), float(max_health), float(speed), float(power)]
                        for step, seed, max_health, speed, power in records}}


def validate(report, scenario):
    for role in ("host", "client"):
        data = report[role]
        if data["issues"] or not data["complete"] or report["exit_codes"][role] != 0:
            raise ValueError(f"Failed {role}. See summary.json and {role}.log")
        stages = data["records"]
        if scenario == "haven" and list(stages) != ["haven"]:
            raise ValueError(f"Incomplete {role} milestones")
        if scenario != "run":
            continue
        if list(stages) != ["joined", "PyreSeer", "UmbraBlade", "VerdantWarden", "Strider", "buff", "expired", "restarted"]:
            raise ValueError(f"Incomplete {role} milestones")
        seed, max_health, speed, power = stages["expired"]
        if not (math.isclose(stages["buff"][1], max_health + 22, abs_tol=0.01)
                and math.isclose(stages["buff"][2], speed * 0.75, abs_tol=0.01)
                and stages["restarted"][0] != seed and stages["restarted"][1:] == [max_health, speed, power]):
            raise ValueError(f"Incorrect {role} modifiers or restart")
    if report["host"]["records"] != report["client"]["records"]:
        raise ValueError("Replicated state differs from authority")


def run(scenario):
    directory = ROOT / "Saved/DuckQA" / uuid.uuid4().hex
    directory.mkdir(parents=True)
    name = {"run": "lobby and run", "late": "late join", "menu": "menus and discovery", "haven": "Duck Haven", "pads": "jump pads", "punch": "Comet Punch", "bosses": "co-op bosses", "soak": "long fight", "visuals": "guest portals and fox"}[scenario]
    print(f"Evidence for {name} in {directory}", flush=True)
    report = {"status": "FAIL", "scenario": name, "exit_codes": {}}
    processes = {}
    start = time.monotonic()
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            probe.bind(("127.0.0.1", 0))
            port = report["port"] = probe.getsockname()[1]
        try:
            processes["host"] = launch(directory, port, True, scenario)
            log = directory / "host.log"
            # A late guest may only connect once the host is already exploring.
            ready = (lambda: (directory / "in-run").exists()) if scenario in ("late", "haven") else (
                lambda: log.exists() and "DuckCoop ready" in log.read_text(errors="replace"))
            while not ready():
                if processes["host"].poll() is not None or time.monotonic() - start > 90:
                    raise RuntimeError("Host did not start. Check host.console.log and rebuild DuckEditor")
                time.sleep(0.3)
            processes["client"] = launch(directory, port, False, scenario)
            deadline = time.monotonic() + 135 + (SOAK_SECONDS if scenario == "soak" else 0)
            while any(process.poll() is None for process in processes.values()):
                if any(process.poll() for process in processes.values()):
                    break  # One side failed, so the other can only time out
                if time.monotonic() > deadline:
                    raise RuntimeError("Timed out")
                time.sleep(0.3)
        finally:
            for role, process in processes.items():
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=10)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait()
                report["exit_codes"][role] = process.returncode
                path = directory / f"{role}.log"
                if path.exists():
                    report[role] = inspect(path)
        validate(report, scenario)
        if scenario == "bosses":
            client_log = (directory / "client.log").read_text(errors="replace")
            for stage in (2, 3, 4, 5):
                if f"DuckCoop boss stage {stage} guest ok" not in client_log:
                    raise ValueError(f"Guest did not complete boss stage {stage}")
        if scenario == "visuals":
            def gates(role):
                return re.findall(r"DuckVisual gate (\d+) seed (\d+)", (directory / f"{role}.log").read_text(errors="replace"))
            if gates("host") != gates("client") or [stage for stage, _ in gates("client")] != list("12345"):
                raise ValueError("Host and guest did not see the same five stages")
            for shot in [f"{view}{i}" for i in range(1, 6) for view in ("start", "gate")] + ["crouch", "dash", "trick2", "trick3"]:
                if not (directory / f"guest-{shot}.png").stat().st_size:
                    raise ValueError(f"Missing guest screenshot {shot}")
        report["status"] = "PASS"
    except (OSError, RuntimeError, ValueError, KeyError, subprocess.SubprocessError) as error:
        report["error"] = str(error)
    finally:
        report["seconds"] = round(time.monotonic() - start, 2)
        (directory / "summary.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"{report['status']} {name} ({report['seconds']} s) {report.get('error', '')}".rstrip(), flush=True)
    return report["status"] == "PASS"


def main():
    if "--visuals" in sys.argv:
        return 0 if run("visuals") else 1
    if "--pads" in sys.argv:
        return 0 if run("pads") else 1
    if "--punch" in sys.argv:
        return 0 if run("punch") else 1
    if "--soak" in sys.argv:
        return 0 if run("soak") else 1
    if "--bosses" in sys.argv:
        return 0 if run("bosses") else 1
    # Separate ports and evidence folders, so the pairs can run together.
    with ThreadPoolExecutor(3) as pool:
        return 0 if all(list(pool.map(run, ("run", "late", "menu", "haven", "pads", "punch", "bosses")))) else 1


if __name__ == "__main__":
    raise SystemExit(main())

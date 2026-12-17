"""Run two local DuckEditor -game processes after building the Development editor."""
import json
import math
import os
from pathlib import Path
import re
import socket
import subprocess
import time
import uuid

from highlands import PROJECT, ROOT, scan_log


def launch(directory, port, host):
    role = "host" if host else "client"
    editor = Path(os.environ.get("UE_ROOT", Path.home() / "UnrealEngine/5.9.0")) / "Engine/Binaries/Linux/UnrealEditor"
    url = "/Game/Duck/Maps/L_DuckArena?listen" if host else f"127.0.0.1:{port}"
    args = [editor, PROJECT, url, "-game", "-nullrhi", "-nosound", "-unattended", "-nosplash",
            "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False",
            "-multihome=127.0.0.1", "-DuckCoopQA", "-ExecCmds=t.MaxFPS 60,Duck.CoopQA", "-ForceLogFlush",
            f"-Abslog={directory / (role + '.log')}"]
    if host:
        args.extend([f"-port={port}", "-DuckCoopHost"])
    with (directory / f"{role}.console.log").open("w") as console:
        return subprocess.Popen(args, cwd=ROOT, stdout=console, stderr=subprocess.STDOUT)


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


def validate(report):
    for role in ("host", "client"):
        data = report[role]
        if data["issues"] or not data["complete"] or report["exit_codes"][role] != 0:
            raise ValueError(f"Failed {role}. See summary.json and {role}.log")
        stages = data["records"]
        if list(stages) != ["joined", "PyreSeer", "UmbraBlade", "VerdantWarden", "Strider", "buff", "expired", "restarted"]:
            raise ValueError(f"Incomplete {role} milestones")
        seed, max_health, speed, power = stages["expired"]
        if not (math.isclose(stages["buff"][1], max_health + 22, abs_tol=0.01)
                and math.isclose(stages["buff"][2], speed * 0.75, abs_tol=0.01)
                and stages["restarted"][0] != seed and stages["restarted"][1:] == [max_health, speed, power]):
            raise ValueError(f"Incorrect {role} modifiers or restart")
    if report["host"]["records"] != report["client"]["records"]:
        raise ValueError("Replicated state differs from authority")


def main():
    directory = ROOT / "Saved/DuckQA" / uuid.uuid4().hex
    directory.mkdir(parents=True)
    print(f"Evidence in {directory}", flush=True)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    report = {"status": "FAIL", "port": port, "exit_codes": {}}
    processes = {}
    start = time.monotonic()
    try:
        try:
            processes["host"] = launch(directory, port, True)
            log = directory / "host.log"
            while not log.exists() or "DuckCoop ready" not in log.read_text(errors="replace"):
                if processes["host"].poll() is not None or time.monotonic() - start > 90:
                    raise RuntimeError("Host did not start. Check host.console.log and rebuild DuckEditor")
                time.sleep(0.3)
            processes["client"] = launch(directory, port, False)
            for process in processes.values():
                process.wait(timeout=125)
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
        validate(report)
        report["status"] = "PASS"
    except (OSError, RuntimeError, ValueError, KeyError, subprocess.SubprocessError) as error:
        report["error"] = str(error)
        print(f"FAIL {error}")
    finally:
        report["seconds"] = round(time.monotonic() - start, 2)
        (directory / "summary.json").write_text(json.dumps(report, indent=2) + "\n")
    if report["status"] == "PASS":
        print("PASS co-op join, class selection, embark, timed bonus, slow, expiry, restart and menu")
        return 0
    return 1


if __name__ == "__main__":
    raise SystemExit(main())

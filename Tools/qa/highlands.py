"""Build DuckEditor, inspect SM_Belfry and run the standalone Highlands smoke test."""
import argparse
from collections import Counter
import hashlib
import json
import math
import os
from pathlib import Path
import re
import struct
import subprocess
import time
import uuid
from duck_platform import HOST

ROOT = Path(__file__).resolve().parents[2]
PROJECT = ROOT / "Duck.uproject"
TEST = "Duck.Highlands.Opening"
PATROL = "Duck.Highlands.Patrol"


def scan_log(path):
    """Keep line numbers for diagnosis, including UE warnings that precede GAS errors."""
    issues = []
    warnings = Counter()
    with path.open(encoding="utf-8-sig", errors="replace") as stream:
        for number, line in enumerate(stream, 1):
            warning = re.search(r"(\w+): Warning:", line)
            if warning:
                warnings[warning[1]] += 1
            if re.search(r": (?:Error|Fatal):|Ensure condition failed|Assertion failed:|Fatal error:|"
                         r"GameplayEffect /Engine/Transient\..*NOT Supported|"
                         r"(?:PreReplicatedRemove|PostReplicatedAdd).*no UGameplayEffect def", line):
                issues.append(f"{number} {line.strip()}")
    return {"issues": issues, "warnings": dict(warnings)}


def successful_test(output, expected):
    report = json.loads((output / "report/index.json").read_text(encoding="utf-8-sig"))
    tests = report["tests"]
    if len(tests) != 1 or tests[0]["fullTestPath"] != expected or tests[0]["state"] != "Success":
        raise ValueError(f"Expected one successful {expected}. Inspect report/index.json")
    test = tests[0]
    if test["errors"] or test["warnings"]:
        raise ValueError("Unreal reported test errors or warnings. Inspect game.log")
    return test, [entry["event"]["message"] for entry in test["entries"]]


def capture_hash(output, name):
    png = (output / name).read_bytes()
    if (png[:8] != b"\x89PNG\r\n\x1a\n" or png[12:16] != b"IHDR" or
            png[16:24] != struct.pack(">II", 1280, 720) or png[-8:] != bytes.fromhex("49454e44ae426082")):
        raise ValueError(f"Expected a complete 1280x720 {name} for visual review")
    return hashlib.sha256(png).hexdigest()


def verify_patrols(output):
    test, messages = successful_test(output, PATROL)
    samples = [msg for msg in messages if msg.startswith("Patrol ")]
    if [int(m.split()[1]) for m in samples] != list(range(32, 36)):
        raise ValueError("Expected a traversal and patrol sample at each opening")
    shots = {f"patrol-{i}.png": capture_hash(output, f"patrol-{i}.png") for i in range(32, 36)}
    if len(set(shots.values())) != 4:
        raise ValueError("Duplicate patrol frames")
    return {"test": PATROL, "test_seconds": test["duration"], "captures": shots,
            "patrols": samples, "entries": [msg for msg in messages if msg.startswith("Entry ")]}


def verify(output, asset):
    test, messages = successful_test(output, TEST)
    layouts = [msg for msg in messages if msg.startswith("Stage ")]
    routes = {1: {}, 2: {}}
    for layout in layouts:
        match = re.fullmatch(r"Stage ([12]) seed (\d+) encoded \d+ route (\d+->\d+) "
                             r"chests \d+ vaults \d+ shrines \d+", layout)
        if not match:
            raise ValueError(f"Invalid layout evidence {layout!r}")
        routes[int(match[1])][int(match[2])] = match[3]
    if (len(layouts) != 20 or set(routes[2]) != set(range(16, 32)) or
            len(set(routes[2].values())) != 16 or
            routes[1] != {44 + i: routes[2][16 + i] for i in range(4)}):
        raise ValueError("Incomplete Highlands journey coverage")
    captures = {}
    for name in ("opening", "belfry"):
        camera, = [msg for msg in messages if msg.startswith(f"{name} seed 32 class 0 camera ")]
        captures[f"{name}.png"] = {"camera": camera, "sha256": capture_hash(output, f"{name}.png")}
    if len({capture["sha256"] for capture in captures.values()}) != 2:
        raise ValueError("Duplicate gameplay captures")
    size, = [msg.split()[1:] for msg in messages if msg.startswith("BelfryCm ")]
    cm = [float(value) for value in size]
    slots = [msg.removeprefix("BelfrySlot ") for msg in messages if msg.startswith("BelfrySlot ")]
    if len(cm) != 3 or not all(math.isclose(a, b, abs_tol=1.0, rel_tol=0)
                               for a, b in zip(cm, asset["size_cm"], strict=True)):
        raise ValueError(f"Belfry bounds differ by over 1 cm. Unreal {cm}, Blender {asset['size_cm']}")
    if not slots or slots != asset["slots"]:
        raise ValueError(f"Belfry slots differ. Unreal {slots}, Blender {asset['slots']}")
    return {"test": TEST, "test_seconds": test["duration"], "captures": captures, "layouts": layouts,
            "unreal_size_cm": cm, "unreal_slots": slots, "pickups": [m for m in messages if m.startswith("Pickup ")]}


def unreal_env(directory):
    env = os.environ.copy()
    if HOST.windows:
        # Editor SDK probes also invoke Build.bat, whose delayed expansion corrupts '!' in TEMP.
        temp = directory / "Temp"
        temp.mkdir(exist_ok=True)
        env.update(TMP=str(temp), TEMP=str(temp), DOTNET_CLI_HOME=str(temp))
    return env


def execute(command, logfile, timeout):
    env = unreal_env(logfile.parent) if command[0] != HOST.blender else None
    with logfile.open("w") as log:
        subprocess.run(command, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                       check=True, timeout=timeout)


def run(patrols=False):
    engine = HOST.engine
    blender = HOST.blender
    output = ROOT / "Saved/DuckQA" / uuid.uuid4().hex
    output.mkdir(parents=True)
    print(f"Evidence in {output}", flush=True)
    result = {"status": "FAIL", "visual_review": "pending"}
    start = time.monotonic()
    try:
        version = json.loads((engine / "Build/Build.version").read_text())
        result["engine"] = version
        if (version["MajorVersion"], version["MinorVersion"]) != (5, 9):
            raise ValueError("Duck requires UE 5.9. Check UE_ROOT")
        print("Building DuckEditor", flush=True)
        execute(HOST.build_args(PROJECT, output), output / "build.log", 1200)
        if not patrols:
            print("Inspecting staged Belfry", flush=True)
            execute([blender, "-b", "--factory-startup", "--python-exit-code", "1",
                     "-P", Path(__file__).with_name("belfry.py").resolve()], output / "blender.log", 90)
            asset, = [json.loads(line.removeprefix("DUCK_ASSET "))
                      for line in (output / "blender.log").read_text().splitlines() if line.startswith("DUCK_ASSET ")]
            result["staging"] = asset
        expected = PATROL if patrols else TEST
        print(f"Running {expected}", flush=True)
        log = output / "game.log"
        # Leave evidence even if the editor or its parent process is terminated.
        (output / "summary.json").write_text(json.dumps(
            dict(result, status="INCOMPLETE", test=expected, build="PASS"), indent=2) + "\n")
        try:
            execute([HOST.editor, PROJECT, "/Game/Duck/Maps/L_DuckArena",
                     # The interactive editor owns the MCP listener during QA.
                     "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False",
                     "-game", "-RenderOffscreen", "-unattended", "-NoSound", "-NoSplash", "-NoPause",
                     "-windowed", "-ResX=1280", "-ResY=720", f"-ExecCmds=Automation RunTests {expected};Quit",
                     f"-DuckQA={output.name}", f"-Abslog={log}", f"-ReportExportPath={output / 'report'}"],
                    output / "console.log", 300)
        finally:
            if log.is_file():
                result.update(scan_log(log))
        if not log.is_file() or not log.stat().st_size or result["issues"]:
            raise ValueError("Missing game.log or runtime errors. Inspect summary.json and game.log")
        result.update(verify_patrols(output) if patrols else verify(output, asset))
        result["status"] = "PASS"
    except (OSError, ValueError, KeyError, IndexError, TypeError, subprocess.SubprocessError) as error:
        result["error"] = str(error)
        print(f"FAIL {error}")
    finally:
        result["elapsed_seconds"] = round(time.monotonic() - start, 2)
        (output / "summary.json").write_text(json.dumps(result, indent=2) + "\n")
    if result["status"] != "PASS":
        return 1
    print(f"PASS {expected} in {result['elapsed_seconds']} s. Review {', '.join(result['captures'])}")
    return 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--patrols", action="store_true", help="Walk through all four gates and sample arriving enemies")
    parser.add_argument("--scan-log", type=Path, help="Only scan a saved Unreal log for errors and GAS replication issues")
    args = parser.parse_args()
    if args.scan_log:
        if not args.scan_log.is_file() or not args.scan_log.stat().st_size:
            parser.error(f"Missing or empty log {args.scan_log}")
        findings = scan_log(args.scan_log)
        print(json.dumps(findings, indent=2))
        raise SystemExit(int(bool(findings["issues"])))
    raise SystemExit(run(args.patrols))

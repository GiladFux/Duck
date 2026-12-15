"""Cook and stage Duck Linux Development, then profile a real packaged Embark."""
import argparse
import csv
import json
import math
import os
from pathlib import Path
import re
import statistics
import struct
import subprocess
import sys
import time
import uuid

from highlands import PROJECT, ROOT, execute, scan_log


CONTENT = ROOT / "Content/Duck"
ASSET_FOLDERS = ("Audio", "VFX", "Textures/Icons", "Textures/UI", "UI/Fonts", "UI/Fonts/Faces")
LANDMARKS = ("Meshes/SM_Belfry", "Meshes/SM_StageTerrain", "Materials/M_DuckStylized",
             "Materials/Highlands/MI_Ashlar")
HUD = {"SerifFont": "F_DuckSerif", "SansFont": "F_DuckSans", "AbilityEmblems": "T_AbilityEmblems"}


def package(folder):
    engine = Path(os.environ.get("UE_ROOT", Path.home() / "UnrealEngine/5.9.0")) / "Engine"
    version = json.loads((engine / "Build/Build.version").read_text())
    if (version["MajorVersion"], version["MinorVersion"]) != (5, 9):
        raise ValueError("Expected UE 5.9 in UE_ROOT")
    # In 5.9 the cooker uses this path verbatim, but staging appends Linux unless already present.
    execute([engine / "Build/BatchFiles/RunUAT.sh", "BuildCookRun", f"-project={PROJECT}",
             "-nop4", "-unattended", "-platform=Linux", "-clientconfig=Development",
             "-build", "-cook", "-stage", "-pak", "-package", "-nodebuginfo",
             f"-CookOutputDir={folder / 'cook/Linux'}", f"-StagingDirectory={folder / 'stage'}"],
            folder / "uat.log", 5400)


def cook_coverage(cook):
    # Some source assets may be intentionally unused. The runtime checks below decide pass/fail.
    referenced = set((cook / "Duck/Metadata/ReferencedSet.txt").read_text(encoding="utf-8-sig").lower().splitlines())
    packages = {"/game/duck/" + p.relative_to(CONTENT).with_suffix("").as_posix().lower()
                for p in CONTENT.rglob("*.uasset")}
    return {"source_assets": len(packages), "referenced": len(packages & referenced),
            "unreferenced": sorted(packages - referenced)}


def launch(folder, output):
    exe = folder / "stage/Linux/Duck/Binaries/Linux/Duck"
    if not exe.is_file() or not any((exe.parents[2] / "Content/Paks").glob("*.pak")):
        raise ValueError(f"Missing staged Development game or package at {exe}")
    # UE 5.9 CSV frame commands execute through the local player. No fixed time step.
    commands = [
        "80:getall DuckGameState StagePhase",
        f"90:shot filename={output / 'menu.png'} -nosuffix",
        "125:ke DuckGameMode StartSinglePlayerRun 0",
        "280:getall DuckGameState StagePhase",
        "281:getall DuckWorldBuilder StageLayoutSeed",
        *(f"282:getall DuckHUD {field}" for field in HUD),
        *(f"285:getall DuckContentRegistry {field}" for field in
          ("Classes", "Items", "Relics", "Enemies", "StageThemes")),
        *(f"290:AssetRegistry.GetByPath /Game/Duck/{path}" for path in ASSET_FOLDERS),
        *(f"295:AssetRegistry.GetByName /Game/Duck/{path}" for path in LANDMARKS),
        f"1180:shot filename={output / 'gameplay.png'} -nosuffix",
        "1210:getall DuckGameState StagePhase",
    ]
    execute([exe, "-unattended", "-NoSplash", "-NoSound", "-RenderOffscreen", "-windowed",
             "-ResX=1280", "-ResY=720", f"-UserDir={output / 'user'}/", f"-Abslog={output / 'game.log'}",
             "-csvCaptureFrames=1250", "-csvCompression=0", "-ExitAfterCsvProfiling",
             "-csvExecCmds=" + ",".join(commands)], output / "console.log", 240)


def profile(output):
    files = list((output / "user").rglob("Profiling/CSV/*.csv"))
    if len(files) != 1:
        raise ValueError(f"Expected one fresh frame CSV, found {len(files)}")
    # Capture rows 500–1099 exclude startup, script queries and both screenshots.
    csv.field_size_limit(min(sys.maxsize, 2**31 - 1))
    with files[0].open(encoding="utf-8-sig", newline="") as stream:
        rows = csv.reader(stream)
        index = [value.lower() for value in next(rows, [])].index("frametime")
        sample = [float(row[index]) for i, row in enumerate(rows) if 500 <= i < 1100]
    if len(sample) != 600 or not all(math.isfinite(v) and v > 0 for v in sample):
        raise ValueError("Incomplete or invalid frame timing sample")
    return {"csv": str(files[0].relative_to(output)), "frames": len(sample),
            "median_ms": statistics.median(sample), "p95_ms": sorted(sample)[569], "max_ms": max(sample)}


def verify(output, result):
    log = output / "game.log"
    result.update(scan_log(log))
    text = log.read_text(encoding="utf-8-sig", errors="replace")
    issues = result["issues"]
    issues.extend(line for line in text.splitlines() if "Warning:" in line and "/Game/Duck/" in line
                  and re.search(r"failed to (load|find)|couldn.t find|missing |could not find", line, re.I))
    phases = re.findall(r"\.StagePhase = (?:EDuckStagePhase::)?(\w+)", text)
    result["phases"] = phases
    if phases != ["MainMenu", "Exploring", "Exploring"]:
        issues.append(f"Expected menu, Embark and continued exploration, found {phases}")
    seed = re.search(r"\.StageLayoutSeed = (\d+)", text)
    if seed and int(seed[1]) > 0:
        result["layout_seed"] = int(seed[1])
    else:
        issues.append("Missing layout seed")
    for field, expected in HUD.items():
        if not re.search(rf"\.{field} = .*?/Game/Duck/.*?\.{expected}\b", text):
            issues.append(f"HUD {field} missing {expected}")

    # GETALL emits the actual subsystem arrays, distinguishing authored data from C++ fallbacks.
    actual = set(re.findall(r"\d+: [^\n]*?(/Game/Duck/Data/[\w/]+)\.", text))
    expected = {"/Game/Duck/" + p.relative_to(CONTENT).with_suffix("").as_posix()
                for p in (CONTENT / "Data").rglob("*.uasset")}
    result["catalog_entries"] = len(actual & expected)
    if not expected or expected - actual:
        issues.append(f"Missing from live content registry: {sorted(expected - actual)}")
    cooked = set(re.findall(r"FAssetData for /Game/Duck/([\w/]+)\.", text))
    expected = {f"{folder}/{p.stem}" for folder in ASSET_FOLDERS
                for p in (CONTENT / folder).glob("*.uasset")} | set(LANDMARKS)
    result["asset_registry_entries"] = len(cooked & expected)
    if expected - cooked:
        issues.append(f"Missing from packaged asset registry: {sorted(expected - cooked)}")
    for shot in ("menu.png", "gameplay.png"):
        png = (output / shot).read_bytes()
        if (png[:8] != b"\x89PNG\r\n\x1a\n" or png[16:24] != struct.pack(">II", 1280, 720)
                or png[-8:] != bytes.fromhex("49454e44ae426082")):
            issues.append(f"Missing or incomplete 1280x720 {shot}")
    result["frame_times"] = profile(output)
    if issues:
        raise ValueError(f"{len(issues)} packaged smoke issues. See summary.json")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--smoke-only", type=Path, help="Use an existing run folder containing stage/Linux")
    args = parser.parse_args()
    folder = args.smoke_only.resolve() if args.smoke_only else ROOT / "Saved/DuckQA" / ("package-" + uuid.uuid4().hex)
    if not args.smoke_only:
        folder.mkdir(parents=True)
    elif not folder.is_dir():
        parser.error("Expected an existing run directory")
    output = folder / ("smoke-" + uuid.uuid4().hex)
    output.mkdir()
    print(f"Package {folder}\nEvidence {output}", flush=True)
    result = {"status": "FAIL", "fresh_build": not args.smoke_only, "visual_review": "pending"}
    start = time.monotonic()
    try:
        if not args.smoke_only:
            package(folder)
        if (folder / "cook/Linux").is_dir():
            result["cook"] = cook_coverage(folder / "cook/Linux")
        launch(folder, output)
        verify(output, result)
        result["status"] = "PASS"
        print(f"PASS {result['frame_times']}. Inspect menu.png and gameplay.png.")
        return 0
    except (OSError, ValueError, IndexError, KeyError, csv.Error, subprocess.SubprocessError) as error:
        result["error"] = str(error)
        print(f"FAIL {error}")
        return 1
    finally:
        result["elapsed_seconds"] = round(time.monotonic() - start, 2)
        (output / "summary.json").write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    raise SystemExit(main())

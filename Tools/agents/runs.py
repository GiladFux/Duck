"""Pipelines recorded by themselves: every build-and-test run any AI starts leaves its result in Saved/DuckQA.

Runs in the same folder with no long pause between them are shown as one pipeline. Nothing is executed here.
"""
import json
import os
import re
import time
from datetime import datetime
from pathlib import Path

GAP = 20 * 60
DAYS = 3
MOST = 400
STAGES = ("Build", "Game tests", "Bosses and arenas", "Co-op", "Package")
TEST = re.compile(rb"RunTests?\s+(Duck\.[\w.]+)")
PROJECT = re.compile(r"Command line:.*?-Project=\"?([^\"\s]+)[/\\]Duck\.uproject", re.I)
IMAGES = (".png", ".jpg", ".jpeg")


def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig", errors="replace"))


def stage_of(name, kind):
    if kind in ("coop", "package"):
        return {"coop": "Co-op", "package": "Package"}[kind]
    return "Bosses and arenas" if re.search(r"boss|arena|veil|rook|caldera|crow|fox", name, re.I) else "Game tests"


def started(folder, files):
    """The run folder's own times move as files are added, so use the oldest sign of the run."""
    times = [f.stat().st_mtime for f in files] + [folder.stat().st_mtime]
    try:
        times.append(folder.stat().st_birthtime)
    except AttributeError:
        pass
    return min(times)


def read_run(folder):
    """One run as a job, or None if the folder is not a test run."""
    files = [f for f in folder.iterdir() if f.is_file()]
    summary, report = folder / "summary.json", folder / "report/index.json"
    logs = [f for f in files if f.name.endswith(".log")]
    if not (logs or summary.exists() or report.exists()):
        return None
    begin, newest = started(folder, files), max([f.stat().st_mtime for f in files] + [folder.stat().st_mtime])
    job = {"id": folder.name, "state": "skipped", "note": "", "started": begin, "ended": newest, "attempt": 1, "engine": True,
           "shots": sorted(f.name for f in files if f.suffix.lower() in IMAGES)}
    kind, name = "test", ""
    if folder.name.startswith("package-"):
        kind, name = "package", "Package game"
    elif any(f.name.startswith("host") for f in files):
        kind, name = "coop", "Co-op"
    smokes = sorted((f for f in folder.glob("smoke-*") if f.is_dir()), key=lambda f: f.stat().st_mtime) if kind == "package" else []
    if smokes:  # the verdict is in the newest smoke test, which can be run again days later in the same folder
        summary, inside = smokes[-1] / "summary.json", [f for f in smokes[-1].iterdir() if f.is_file()]
        newest = max([f.stat().st_mtime for f in inside] + [smokes[-1].stat().st_mtime])
        if newest - begin > 2 * 3600:
            begin = started(smokes[-1], inside)
        job.update(started=begin, ended=newest)
    data = load(summary) if summary.exists() else {}
    if data:
        name = name if kind == "package" else data.get("test", "").removeprefix("Duck.").replace(".", " ") or (data.get("scenario") or name or "Highlands")
        if kind == "coop" and "co-op" not in name.lower():
            name = f"Co-op: {name}"
        issues = [i for side in (data, data.get("host") or {}, data.get("client") or {}) for i in side.get("issues") or []]
        job.update(state={"PASS": "passed", "FAIL": "failed"}.get(data.get("status"), "skipped"), ended=summary.stat().st_mtime,
                   note=str(data.get("error") or (f"{len(issues)} issues. First: {issues[0]}" if issues else ""))[:400])
    elif report.exists():
        result = load(report)
        tests = result.get("tests") or []
        names = [t.get("fullTestPath", "").removeprefix("Duck.").replace(".", " ") for t in tests]
        name = names[0] + (f" and {len(names) - 1} more" if len(names) > 1 else "") if names else "Unreal tests"
        bad = result.get("failed", 0) + result.get("notRun", 0) + result.get("inProcess", 0)
        good = result.get("succeeded", 0) + result.get("succeededWithWarnings", 0)
        errors = [e["event"]["message"] for t in tests for e in t.get("entries") or [] if e.get("event", {}).get("type") == "Error"]
        job.update(state="failed" if bad else "passed" if good else "skipped", ended=report.stat().st_mtime,
                   note=str(errors[0])[:400] if errors else "" if good or bad else "The report has no tests.")
    else:
        for log in logs:
            with open(log, "rb") as handle:
                found = TEST.search(handle.read(200_000))
            if found:
                name = found[1].decode().removeprefix("Duck.").replace(".", " ")
                break
        # No verdict was written: still going, or it was stopped.
        job.update(state="running", ended=None) if time.time() - newest < 90 else job.update(
            state="canceled", note="It ended without writing a result.")
    job["name"] = name or "Unreal run"
    job["stage"] = stage_of(job["name"], kind)
    return job


def build_logs():
    """Unreal's build tool keeps its last logs here, whoever started the build."""
    home = Path.home()
    for base in (home / ".config/Epic/UnrealBuildTool", Path(os.environ.get("LOCALAPPDATA", home)) / "UnrealBuildTool"):
        yield from base.glob("Log*.txt")


def read_build(path):
    text = path.read_text(encoding="utf-8", errors="replace")
    project = PROJECT.search(text)
    if not project or not re.search(r"Command line:.*DuckEditor", text):
        return None
    info, result = path.stat(), re.findall(r"^Result: (\w+)", text, re.M)
    clock = re.match(r"\ufeff?Log started at .*?\((\S+?)Z\)", text)
    begin = datetime.fromisoformat(clock[1] + "+00:00").timestamp() if clock else info.st_mtime
    state = ("passed" if result[-1] == "Succeeded" else "failed") if result else "running" if time.time() - info.st_mtime < 300 else "canceled"
    error = re.search(r"^.*\berror\b.*$", text, re.M | re.I) if state == "failed" else None
    return project[1], {"id": f"build-{int(begin)}-{Path(project[1]).name}", "name": "Editor build", "stage": "Build", "state": state, "started": begin,
                        "ended": None if state == "running" else info.st_mtime, "attempt": 1, "engine": True, "shots": [],
                        "note": error[0].strip()[:400] if error else ""}


class Runs:
    def __init__(self):
        self.cache, self.groups, self.folders = {}, [], {}

    def scan(self, worktrees):
        """Look for new results. Finished runs are read once; only recent or unfinished ones are read again."""
        found, cutoff = [], time.time() - DAYS * 86400
        for tree in worktrees:
            base = Path(tree["path"]) / "Saved/DuckQA"
            try:
                entries = [(f.stat().st_mtime, f) for f in base.iterdir() if f.is_dir()]
            except OSError:
                continue
            found += [(at, f, tree) for at, f in entries if at > cutoff]
        found = sorted(found, key=lambda e: -e[0])[:MOST]
        cache, folders, by_tree = {}, {}, {}
        for at, folder, tree in found:
            key = str(folder)
            known = self.cache.get(key)
            if not known or known["at"] != at or known["job"] and known["job"]["state"] in ("running", "canceled"):
                try:
                    known = {"at": at, "job": read_run(folder)}
                except (OSError, ValueError, KeyError, TypeError, AttributeError):
                    known = {"at": at, "job": None}  # half-written; read again when it changes
                    if time.time() - at < 300:
                        known["at"] = None
            cache[key] = known
            if known["job"]:
                folders[folder.name] = folder
                by_tree.setdefault(tree["path"], (tree, []))[1].append(known["job"])
        trees = {str(Path(t["path"])): t for t in worktrees}
        for path in build_logs():
            try:
                at = path.stat().st_mtime
                if at < cutoff:
                    continue
                known = self.cache.get(str(path))
                if not known or known["at"] != at or known["job"] and known["job"][1]["state"] == "running":
                    known = {"at": at, "job": read_build(path)}
            except OSError:
                continue
            cache[str(path)] = known
            if known["job"] and known["job"][0] in trees:
                tree = trees[known["job"][0]]
                folders[known["job"][1]["id"]] = path
                by_tree.setdefault(tree["path"], (tree, []))[1].append(known["job"][1])
        self.cache, self.folders = cache, folders
        self.groups = sorted((g for tree, jobs in by_tree.values() for g in self.group(tree, jobs)), key=lambda g: -g["updated"])[:60]

    @staticmethod
    def group(tree, jobs):
        batches, last = [], 0
        for job in sorted(jobs, key=lambda j: j["started"]):
            if not batches or job["started"] - last > GAP:
                batches.append([])
            batches[-1].append(job)
            last = max(last, job["ended"] or time.time())
        for batch in batches:
            latest, tries = {}, {}
            for job in batch:  # the same test run again is a retry, like in any pipeline
                latest[job["name"]] = job
                tries[job["name"]] = tries.get(job["name"], 0) + 1
            shown = [{**j, "attempt": tries[j["name"]]} for j in sorted(latest.values(), key=lambda j: j["started"])]
            states = [j["state"] for j in shown]
            yield {"id": f"auto-{batch[0]['id']}", "recorded": True, "folder": tree["path"], "branch": tree["branch"], "agent": None,
                   "commit": "", "dirty": 0, "subject": "", "created": batch[0]["started"],
                   "updated": max(j["ended"] or time.time() for j in batch), "runs": len(batch),
                   "state": next((s for s in ("running", "failed", "passed", "canceled") if s in states), "skipped"),
                   "stages": [s for s in STAGES if any(j["stage"] == s for j in shown)], "jobs": shown}

    def log(self, key, start=0, most=400_000):
        folder = self.folders.get(key)
        if not folder:
            return {"text": "This run is no longer listed.", "next": 0, "attempt": 1}
        names = ("game.log", "host.log", "console.log", "build.log", "uat.log", "ubt.log")
        path = folder if folder.is_file() else next((folder / n for n in names if (folder / n).is_file()), None) or next(iter(sorted(folder.glob("*.log"))), None)
        if not path:
            return {"text": "", "next": 0, "attempt": 1}
        with open(path, "rb") as handle:
            size = handle.seek(0, 2)
            begin = max(start, size - most)
            handle.seek(begin)
            data = handle.read()
        data = data[:data.rfind(b"\n") + 1]
        return {"text": data.decode("utf-8", "replace").replace("\r\n", "\n"), "next": begin + len(data), "attempt": 1, "cut": begin > start}

    def image(self, key, name):
        folder = self.folders.get(key)
        names = {f.name: f for f in folder.iterdir() if f.suffix.lower() in IMAGES} if folder and folder.is_dir() else {}
        return names.get(name)

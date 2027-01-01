"""Pipelines: run the project's own checks on any folder, stage by stage. Jobs are in pipelines.json."""
import json
import re
import subprocess
import sys
import time
from pathlib import Path

import common
from common import LOCK, HubError, changed_files, git, proc_start, spawn, stop_tree, write_json

HERE = Path(__file__).resolve().parent
ANSI = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]|\r(?=\n)")
KEEP = 60
ENDED = ("passed", "failed", "canceled", "skipped")


def load_config():
    return json.loads((HERE / "pipelines.json").read_text(encoding="utf-8"))


def fill(argv, folder):
    sys.path.insert(0, str(HERE.parent / "qa"))
    try:
        from duck_platform import HOST
    finally:
        sys.path.pop(0)
    values = {"python": sys.executable, "build": HOST.build, "target": HOST.target,
              "project": Path(folder) / "Duck.uproject"}
    return [re.sub(r"\{(\w+)\}", lambda m: str(values.get(m.group(1), m.group(0))), part) for part in argv]


class Pipelines:
    def __init__(self, state_dir, busy):
        """busy(folder, engine) returns why a run cannot start there now, or None."""
        self.dir, self.busy = state_dir / "pipelines", busy
        self.dir.mkdir(parents=True, exist_ok=True)
        self.file = self.dir / "pipelines.json"
        self.items = json.loads(self.file.read_text()) if self.file.exists() else []
        self.procs = {}

    def save(self):
        write_json(self.file, self.items)

    def get(self, number):
        item = next((p for p in self.items if p["id"] == number), None)
        if not item:
            raise HubError("That pipeline no longer exists.")
        return item

    def job(self, number, key):
        item = self.get(number)
        job = next((j for j in item["jobs"] if j["id"] == key), None)
        if not job:
            raise HubError("That job is not part of this pipeline.")
        return item, job

    @staticmethod
    def state(item):
        states = [j["state"] for j in item["jobs"]]
        if "running" in states:
            return "running"
        if "waiting" in states:
            return "waiting"
        return next((s for s in ("failed", "canceled", "passed") if s in states), "skipped")

    def active_in(self, folder):
        return any(Path(p["folder"]) == Path(folder) and self.state(p) in ("running", "waiting") for p in self.items)

    def create(self, folder, jobs, agent=None):
        config = load_config()
        chosen = [j for j in config["jobs"] if j["id"] in (jobs or [])]
        if not chosen:
            raise HubError("Pick at least one job.")
        with LOCK:
            reason = self.busy(folder, any(j.get("engine") for j in chosen))
            if reason:
                raise HubError(reason)
            if self.active_in(folder):
                raise HubError("A pipeline is already running in that folder.")
            commit, _, subject = git("log", "-1", "--format=%h %s", cwd=folder).stdout.strip().partition(" ")
            item = {"id": max((p["id"] for p in self.items), default=0) + 1, "folder": str(folder), "agent": agent,
                    "branch": git("branch", "--show-current", cwd=folder).stdout.strip(), "commit": commit,
                    "subject": subject, "dirty": len(changed_files(folder)), "created": time.time(),
                    "stages": [s for s in config["stages"] if any(j["stage"] == s for j in chosen)],
                    "jobs": [{"id": j["id"], "name": j["name"], "stage": j["stage"], "engine": bool(j.get("engine")),
                              "minutes": j["minutes"], "run": j["run"], "file": j.get("file"), "state": "waiting",
                              "attempt": 0, "started": None, "ended": None, "note": ""} for j in chosen]}
            self.items.append(item)
            while len(self.items) > KEEP and self.state(self.items[0]) in ENDED:
                old = self.items.pop(0)
                for path in self.dir.glob(f"{old['id']}-*"):
                    path.unlink()
            self.save()
        return item["id"]

    def start(self, item, job):
        if not Path(item["folder"]).is_dir():
            job.update(state="failed", note="The folder was removed.", ended=time.time())
            return
        if job["file"] and not (Path(item["folder"]) / job["file"]).exists():
            job.update(state="skipped", note=f"This folder has no {job['file']}.")
            return
        job["attempt"] += 1
        base = self.dir / f"{item['id']}-{job['id']}-{job['attempt']}"
        job.update(log=f"{base}.log", result=f"{base}.exit", state="running", started=time.time(), ended=None, note="")
        try:
            # The wrapper records the exit code, so a restarted hub still learns the result.
            argv = [sys.executable, "-B", str(HERE / "pipelines.py"), job["result"], *fill(job["run"], item["folder"])]
            with open(job["log"], "wb") as log:
                proc = spawn(argv, cwd=item["folder"], stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
        except OSError as error:
            job.update(state="failed", note=f"Could not start: {error}", ended=time.time())
            return
        job.update(pid=proc.pid, start_id=proc_start(proc.pid))
        self.procs[proc.pid] = proc

    def finish(self, job):
        """Close a running job if its process has ended. Returns True if it did."""
        proc = self.procs.get(job["pid"])
        alive = proc.poll() is None if proc else bool(job["start_id"]) and proc_start(job["pid"]) == job["start_id"]
        if alive:
            if time.time() - job["started"] > job["minutes"] * 60 and not job.get("stopping"):
                job.update(stopping="failed", note=f"Stopped after the {job['minutes']} minute limit.")
                stop_tree(job["pid"])
            return False
        self.procs.pop(job["pid"], None)
        try:
            code = int(Path(job["result"]).read_text())
        except (OSError, ValueError):
            code = None
        stopping = job.pop("stopping", None)
        job.update(ended=time.time(), state=stopping or ("passed" if code == 0 else "failed"))
        if not stopping and code != 0:
            job["note"] = "It ended without a result." if code is None else f"Exit code {code}."
        return True

    def tick(self):
        with LOCK:
            changed = False
            for item in self.items:
                for job in item["jobs"]:
                    if job["state"] == "running":
                        changed |= self.finish(job)
            engine = any(j["state"] == "running" and j["engine"] for p in self.items for j in p["jobs"])
            for item in self.items:
                for stage in item["stages"]:
                    jobs = [j for j in item["jobs"] if j["stage"] == stage]
                    for job in [j for j in jobs if j["state"] == "waiting"]:
                        if job["engine"] and engine:
                            continue  # one Unreal job at a time on this PC
                        self.start(item, job)
                        engine |= job["engine"] and job["state"] == "running"
                        changed = True
                    if any(j["state"] in ("running", "waiting") for j in jobs):
                        break
                    if any(j["state"] in ("failed", "canceled") for j in jobs):
                        for job in item["jobs"]:
                            if job["state"] == "waiting":
                                job.update(state="skipped", note="An earlier stage did not pass.", blocked=True)
                                changed = True
                        break
            if changed:
                self.save()

    def cancel(self, number):
        with LOCK:
            for job in self.get(number)["jobs"]:
                if job["state"] == "waiting":
                    job.update(state="canceled", note="Canceled.")
                elif job["state"] == "running":
                    job.update(stopping="canceled", note="Canceled.")
                    stop_tree(job["pid"])
            self.save()

    def retry(self, number, key):
        with LOCK:
            item, job = self.job(number, key)
            if self.state(item) not in ENDED:
                raise HubError("Wait for this pipeline to finish, or cancel it first.")
            reason = self.busy(item["folder"], job["engine"])
            if reason:
                raise HubError(reason)
            if self.active_in(item["folder"]):
                raise HubError("A pipeline is already running in that folder.")
            later = item["stages"][item["stages"].index(job["stage"]) + 1:]
            for other in item["jobs"]:
                if other is job or other.pop("blocked", None) or (other["stage"] in later and other["state"] == "canceled"):
                    other.update(state="waiting", note="", started=None, ended=None)
            item["dirty"] = len(changed_files(item["folder"])) if Path(item["folder"]).is_dir() else item["dirty"]
            self.save()

    def summary(self):
        keys = ("id", "name", "stage", "state", "started", "ended", "note", "attempt", "engine")
        return [{**{k: v for k, v in p.items() if k != "jobs"}, "state": self.state(p),
                 "jobs": [{k: j[k] for k in keys} for j in p["jobs"]]} for p in reversed(self.items)]

    def latest(self, agent):
        return next((p for p in reversed(self.items) if p["agent"] == agent), None)

    def log(self, number, key, start=0, attempt=0, most=400_000):
        _, job = self.job(number, key)
        if not job.get("log"):
            return {"text": "", "next": 0, "attempt": 0}
        if attempt != job["attempt"]:
            start = 0  # the job was retried, so this is a different file
        try:
            with open(job["log"], "rb") as handle:
                size = handle.seek(0, 2)
                begin = max(start, size - most)
                handle.seek(begin)
                data = handle.read()
        except OSError:
            return {"text": "There is no log for this job.", "next": 0, "attempt": job["attempt"]}
        if job["state"] == "running":
            data = data[:data.rfind(b"\n") + 1]  # never split a line that is still being written
        text = ANSI.sub("", data.decode("utf-8", "replace"))
        return {"text": text, "next": begin + len(data), "attempt": job["attempt"], "cut": begin > start}


if __name__ == "__main__":
    status = 1
    try:
        status = subprocess.call(sys.argv[2:])
    except OSError as problem:
        print(problem, flush=True)
    Path(sys.argv[1]).write_text(str(status))
    raise SystemExit(status)

"""Hub tests with fake CLIs: no AI is called and the real project is not touched."""
import json
import os
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.request
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import common
import hub
import runs
import steps
import usage

FAKE = '''#!/usr/bin/env python3
import json, sys, time
text = sys.stdin.read()
print(json.dumps({"type": "system", "session_id": "s1"}), flush=True)
if "SLEEP" in text: time.sleep(60)
if "SLOW" in text: time.sleep(1)
if "WRITE" in text: open("made.txt", "w").write("x")
print(json.dumps({"type": "assistant", "message": {"content": [{"type": "text", "text": "resumed" if "--resume" in sys.argv else "first"}]}}))
print(json.dumps({"type": "result", "is_error": "FAIL" in text, "result": "broke", "usage": {"output_tokens": 5}}))
'''


class HubTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name) / "Duck"
        root.mkdir()
        for args in (["init", "-q", "-b", "main"], ["-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q",
                                                  "--allow-empty", "-m", "x"]):
            subprocess.run(["git", *args], cwd=root, check=True)
        (root / ".git/info/exclude").write_text("Saved/\n")
        fake = Path(temp.name) / "fake"
        fake.write_text(FAKE)
        fake.chmod(0o755)
        patch = mock.patch.object(common, "ROOT", root)
        patch.start()
        self.addCleanup(patch.stop)
        for name, value in {"ROOT": root, "STATE": root / "Saved/AgentHub", "SKILLS": root / ".agents/skills",
                            "WORKTREES": root / "Saved/worktrees", "PROVIDERS": dict.fromkeys(hub.PROVIDERS, str(fake))}.items():
            patch = mock.patch.object(hub, name, value)
            patch.start()
            self.addCleanup(patch.stop)
        top = hub.git("rev-parse", "--show-toplevel").stdout.strip()
        self.assertEqual(Path(top).resolve(), root.resolve(), "tests must never use the real repository")
        self.root, self.hub = root, hub.Hub()

    def make(self, title="One", task="hello", **extra):
        return self.hub.create({"title": title, "task": task, "provider": "claude", "access": "edit",
                                "folder": "new", **extra})

    def settle(self, agent_id, h=None):
        h = h or self.hub
        for _ in range(100):
            h.tick()
            if not h.alive(h.agents[agent_id]):
                return h.agents[agent_id]["state"]
            time.sleep(0.05)
        self.fail("agent did not finish")

    def test_queue_resumes_same_session(self):
        one = self.make(task="SLOW")
        self.hub.send(one, "again")
        self.settle(one)
        self.assertEqual(self.settle(one), "waiting")
        texts = [e["text"] for e in self.hub.detail(one)["events"]]
        self.assertEqual(texts, ["SLOW", "first", "again", "resumed"])

    def test_failure_is_reported(self):
        one = self.make(task="FAIL")
        self.assertEqual(self.settle(one), "failed")
        self.assertEqual(self.hub.detail(one)["error"], "broke")

    def test_odd_output_does_not_hide_the_rest(self):
        one = self.make()
        self.settle(one)
        with open(self.hub.agents[one]["turns"][0]["raw"], "a") as raw:
            raw.write('{"type":"system","subtype":"permission_denied","message":"no"}\n{"type":"assistant",'
                      '"message":{"content":["odd"]}}\n{"type":"assistant","message":{"content":'
                      '[{"type":"text","text":"after"}]}}\n')
        with mock.patch("builtins.print"):
            self.assertEqual(self.hub.detail(one)["events"][-1]["text"], "after")

    def test_manager_gets_changed_files(self):
        one = self.make(task="WRITE")
        self.settle(one)
        with mock.patch.object(self.hub, "create") as create:
            self.hub.manager()
        self.assertIn("made.txt", create.call_args.args[0]["task"])

    def jobs(self, **code):
        """Use tiny jobs, written as name=python code; names starting with e need the engine."""
        config = {"stages": ["A", "B"], "presets": [{"id": "quick", "name": "Q", "jobs": list(code)}], "jobs": [
            {"id": n, "name": n, "stage": n[1].upper(), "minutes": 1, "engine": n[0] == "e",
             "run": ["{python}", "-c", c]} for n, c in code.items()]}
        for module in ("hub", "pipelines"):
            patch = mock.patch(f"{module}.load_config", lambda: config)
            patch.start()
            self.addCleanup(patch.stop)

    def finish(self, number, pipelines=None):
        pipelines = pipelines or self.hub.pipelines
        for _ in range(200):
            pipelines.tick()
            item = pipelines.get(number)
            if pipelines.state(item) not in ("running", "waiting"):
                return pipelines.state(item), {j["id"]: j["state"] for j in item["jobs"]}
            time.sleep(0.05)
        self.fail("pipeline did not finish")

    def test_pipeline_stops_at_failed_stage_then_retries(self):
        self.jobs(ja="import os;print('hi');raise SystemExit(not os.path.exists('ok'))", jb="print('last')")
        number = self.hub.run_checks({"folder": str(self.root), "jobs": ["ja", "jb"]})
        self.assertEqual(self.finish(number), ("failed", {"ja": "failed", "jb": "skipped"}))
        (self.root / "ok").touch()
        self.hub.pipelines.retry(number, "ja")
        self.assertEqual(self.finish(number), ("passed", {"ja": "passed", "jb": "passed"}))
        self.assertEqual(self.hub.pipelines.log(number, "jb")["text"], "last\n")

    def test_pipeline_cancel_and_one_engine_job(self):
        self.jobs(ea="import time;time.sleep(60)", eaa="import time;time.sleep(60)")
        number = self.hub.run_checks({"folder": str(self.root), "jobs": ["ea", "eaa"]})
        self.hub.pipelines.tick()
        self.assertEqual([j["state"] for j in self.hub.pipelines.get(number)["jobs"]], ["running", "waiting"])
        self.hub.pipelines.cancel(number)
        self.assertEqual(self.finish(number), ("canceled", {"ea": "canceled", "eaa": "canceled"}))

    def test_pipeline_result_survives_hub_restart(self):
        self.jobs(ja="import time;time.sleep(.5);raise SystemExit(3)")
        number = self.hub.run_checks({"folder": str(self.root), "jobs": ["ja"]})
        self.hub.pipelines.tick()
        again = hub.Hub().pipelines
        for proc in self.hub.pipelines.procs.values():
            proc.wait()  # a real restart leaves no parent behind to keep a zombie
        self.assertEqual(self.finish(number, again)[0], "failed")
        self.assertEqual(again.get(number)["jobs"][0]["note"], "Exit code 3.")

    def test_checks_follow_an_agent_and_failures_go_back(self):
        self.jobs(ja="print('error: bad duck');raise SystemExit(1)")
        one = self.make(checks="quick")
        self.settle(one)
        number = self.hub.pipelines.latest(one)["id"]
        with self.assertRaises(hub.HubError):
            self.hub.send(one, "more")  # its files are being checked
        self.finish(number)
        self.assertEqual(self.hub.detail(one)["checks"], {"id": number, "state": "failed", "old": False})
        self.hub.fix(number, "ja")
        self.assertIn("error: bad duck", self.hub.agents[one]["turns"][-1]["shown"])
        self.assertTrue(self.hub.detail(one)["checks"]["old"])

    def test_map_steps(self):
        (self.root / "Source").mkdir()
        (self.root / "Source/DuckEclipseVeil.cpp").touch()
        tool = lambda **args: {"kind": "tool", "name": "Bash", "text": "x", **steps.facts("Bash", args)}
        turns = steps.build([
            {"kind": "user", "text": "make veil better", "at": 1}, {"kind": "text", "text": "Reading first."},
            tool(command="grep -rn test_hub.py Source > /tmp/out.txt"),
            {"kind": "text", "text": "Her dash is too slow."}, tool(command="sed -i s/1/2/ Source/DuckEclipseVeil.cpp"),
            {"kind": "text", "text": "Now checking."}, tool(command="cd x && python3 -B Tools/qa/test_workflow.py | tail"),
            {"kind": "text", "text": "STEP added: Veil's moon dash\nAll done."}])
        self.assertEqual([(s["kind"], s["title"]) for s in turns[0]["steps"]],
                         [("looked", "Reading first"), ("improved", "Eclipse Veil"), ("added", "Veil's moon dash"), ("note", "All done")])
        self.assertEqual(turns[0]["steps"][2]["tests"], 1)

    def test_gemini_sessions_and_usage(self):
        home = Path(self.root.parent) / "home"
        logs = home / ".gemini/antigravity-cli/brain/g1/.system_generated/logs"
        logs.mkdir(parents=True)
        call = lambda name, **args: {"type": "PLANNER_RESPONSE", "tool_calls": [{"name": name, "args": args}]}
        rows = [{"type": "USER_INPUT", "created_at": "2027-01-01T10:00:00Z", "content": "<USER_REQUEST>\nadd boots\n</USER_REQUEST>\nx"},
                call("write_file", Path=str(self.root / "Source/DuckBoots.cpp")), {"type": "GENERIC", "content": "At: 1\nCreated file."},
                {"type": "PLANNER_RESPONSE", "content": "Testing."}, call("run_command", CommandLine="python3 Tools/qa/test_workflow.py"),
                {"type": "GENERIC", "content": "Command exited with code 1."}, {"type": "PLANNER_RESPONSE", "content": "It broke."}]
        (logs / "transcript_full.jsonl").write_text("".join(json.dumps(r) + "\n" for r in rows))
        with hub.sqlite3.connect(home / ".gemini/antigravity-cli/conversation_summaries.db") as db:
            db.execute("create table conversation_summaries (conversation_id, title, preview, workspace_uris, non_top_level, last_modified_time, parent_conversation_id)")
            db.executemany("insert into conversation_summaries values (?, 'Boots', '', ?, ?, 1, '')",
                           [("g1", json.dumps([self.root.as_uri()]), 0), ("g2", json.dumps([self.root.as_uri()]), 1)])
        db.close()
        with mock.patch.object(hub.Path, "home", lambda: home):
            (item,) = hub.terminal_sessions(set())
        self.assertEqual((item["title"], item["last"], item["provider"]), ("Boots", "It broke.", "gemini"))
        cards = steps.build(self.hub.sessions.events("gemini", item["path"]))[0]["steps"]
        self.assertEqual([(c["kind"], c["title"], c["errors"]) for c in cards],
                         [("added", "Boots", 0), ("tested", "Test workflow", 1), ("note", "It broke", 0)])
        report = {"command": {"data": {"groups": [{"name": "Gemini Models", "buckets": [
            {"window": "weekly", "remaining_fraction": .78}, {"window": "5h", "remaining_fraction": .16}]}]}}}
        with mock.patch.object(usage, "run", lambda *a, **k: mock.Mock(stdout=json.dumps(report))):
            self.assertEqual(usage.gemini("agy", None), {"5h": 84, "week": 22})

    def test_recorded_runs_become_pipelines(self):
        base, now = self.root / "Saved/DuckQA", time.time()

        def run(name, minutes_ago, test=None, failed=0, log="RunTests Duck.Haven"):
            folder = base / name
            (folder / "report").mkdir(parents=True)
            (folder / "game.log").write_text(log + "\n")
            (folder / "shot.png").write_bytes(b"png")
            if test:
                (folder / "report/index.json").write_text(json.dumps({"succeeded": 1 - failed, "failed": failed, "tests": [{"fullTestPath": test}]}))
            at = now - minutes_ago * 60
            for path in [*folder.rglob("*"), folder]:
                os.utime(path, (at, at))
        run("old", 300, "Duck.Haven")
        run("a", 10, "Duck.Boss.Veil", failed=1)
        run("b", 5, "Duck.Boss.Veil")
        run("c", 0)
        found = runs.Runs()
        with mock.patch.object(runs, "build_logs", lambda: []), mock.patch.object(
                runs, "started", lambda folder, files: folder.stat().st_mtime):
            found.scan([{"path": str(self.root), "branch": "main"}])
            for name, day, status in (("smoke-1", 1, "FAIL"), ("smoke-2", 0, "PASS")):
                smoke = base / "package-x" / name
                smoke.mkdir(parents=True)
                (smoke / "summary.json").write_text(json.dumps({"status": status}))
                for path in (smoke / "summary.json", smoke):
                    os.utime(path, (now - day * 86400 - 60,) * 2)
            (base / "package-x/uat.log").write_text("x")
            os.utime(base / "package-x/uat.log", (now - 90000,) * 2)
            os.utime(base / "package-x", (now - 90000,) * 2)
            package = runs.read_run(base / "package-x")
            self.assertEqual((package["name"], package["state"]), ("Package game", "passed"))
            self.assertLess(now - package["started"], 3600)
        new, old = found.groups
        self.assertEqual([(j["name"], j["state"], j["attempt"]) for j in new["jobs"]], [("Boss Veil", "passed", 2), ("Haven", "running", 1)])
        self.assertEqual((new["state"], new["stages"], old["state"]), ("running", ["Game tests", "Bosses and arenas"], "passed"))
        self.assertIn("RunTests", found.log("b")["text"])
        self.assertTrue(found.image("b", "shot.png"))
        self.assertIsNone(found.image("b", "../a/shot.png"))

    def test_build_log_is_read(self):
        log = self.root / "Log.txt"
        log.write_text("Log started at 01/01/2027 23:29:23 (2027-01-01T21:29:23Z)\nCommand line: x.dll DuckEditor Linux Development "
                       f"-Project={self.root}/Duck.uproject -WaitMutex\na.cpp(3): error: no\nResult: Failed (OtherCompilationError)\n")
        folder, job = runs.read_build(log)
        self.assertEqual((folder, job["state"], job["started"]), (str(self.root), "failed", 1798838963))
        self.assertIn("error: no", job["note"])

    def test_claude_usage_stops_if_it_ever_costs_tokens(self):
        text = "Current session: 41% used\nCurrent week (all models): 63% used"
        answer = {"num_turns": 0, "total_cost_usd": 0, "usage": {"output_tokens": 0}, "result": text}
        with mock.patch.object(usage.subprocess, "run", lambda *a, **k: mock.Mock(stdout=json.dumps(answer))), \
                mock.patch.object(usage, "claude_allowed", True), mock.patch("builtins.print"):
            self.assertEqual(usage.claude("claude", None), {"5h": 41, "week": 63})
            answer["num_turns"] = 1
            self.assertIsNone(usage.claude("claude", None))
            self.assertFalse(usage.claude_allowed)

    def test_viewing_the_site_never_runs_an_ai(self):
        self.jobs(ja="pass")
        one = self.make()
        self.settle(one)
        number = self.hub.run_checks({"folder": str(self.root), "jobs": ["ja"]})
        self.finish(number)
        server = hub.ThreadingHTTPServer(("127.0.0.1", 0), hub.Handler)
        hub.Handler.hub, hub.Handler.port = self.hub, server.server_port
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        ran, real = [], subprocess.Popen

        def watch(argv, *args, **options):
            ran.append(Path(str(argv[0])).name)
            return real(argv, *args, **options)
        with mock.patch.object(subprocess, "Popen", watch), mock.patch.object(hub.Path, "home", lambda: self.root):
            for path in ("", "app.js", "api/state", f"api/agent?id={one}", f"api/changes?id={one}", f"api/map?source=agent-{one}",
                         f"api/log?pipeline={number}&job=ja", "api/skills", "api/team"):
                urllib.request.urlopen(f"http://127.0.0.1:{server.server_port}/{path}").read()
            for work in (self.hub.tick, self.hub.pipelines.tick, self.hub.scan):
                work()
        self.assertEqual(set(ran), {"git"})

    def test_map_shows_pipelines_and_keeps_ai_titles(self):
        self.jobs(ja="pass")
        one = self.make(checks="quick")
        self.settle(one)
        cards = self.hub.work_map("agent-" + one)["turns"][0]["steps"]
        self.assertEqual([c["kind"] for c in cards], ["note", "checks"])
        answer = json.dumps([{"key": cards[0]["key"], "kind": "fixed", "title": "Gold in co-op"}, {"key": "x", "kind": "evil", "title": "y"}])
        self.hub.titles = steps.read_titles("Sure: " + answer)
        self.assertEqual(self.hub.work_map("agent-" + one)["turns"][0]["steps"][0]["title"], "Gold in co-op")
        with self.assertRaises(hub.HubError):
            self.hub.work_map("session-../../etc/passwd")

    def test_no_checks_while_agent_edits(self):
        self.jobs(ja="pass")
        one = self.make(task="SLEEP")
        with self.assertRaises(hub.HubError):
            self.hub.run_checks({"agent": one, "jobs": ["ja"]})
        self.hub.stop(one)

    def test_stop_and_restart_of_hub(self):
        one = self.make(task="SLEEP")
        again = hub.Hub()  # a new hub must find the agent still running
        self.assertTrue(again.alive(again.agents[one]))
        self.hub.stop(one)
        self.assertEqual(self.settle(one), "stopped")

    def test_conflicts_are_refused(self):
        self.make(owns="Source/Duck", editor=True)
        for extra in ({"owns": "Source/Duck/Relics"}, {"owns": "Source"}, {"editor": True}):
            with self.assertRaises(hub.HubError):
                self.make("Two", **extra)
        self.make("Three", owns="Source/DuckEditor")  # shares a prefix, not a folder
        self.make("Four", folder="main")
        with self.assertRaises(hub.HubError):
            self.make("Five", folder="main")

    def test_done_keeps_unsaved_work(self):
        clean, dirty = self.make(), self.make("Two", task="WRITE")
        for one in (clean, dirty):
            self.settle(one)
            self.assertEqual("+x" in self.hub.changes(one)["diff"], one == dirty)
            self.hub.done(one)
        self.assertFalse(Path(self.hub.agents[clean]["made"]).exists())
        self.assertTrue((Path(self.hub.agents[dirty]["made"]) / "made.txt").exists())

    def test_review_uses_another_ai(self):
        one = self.make()
        self.settle(one)
        with self.assertRaises(hub.HubError):
            self.hub.review(one, "claude")
        review = self.hub.agents[self.hub.review(one, "codex")]
        self.assertEqual((review["access"], review["folder"]), ("read", self.hub.agents[one]["folder"]))

    def test_skill_names_cannot_escape(self):
        text = "---\nname: a\ndescription: b\n---\nhi"
        with self.assertRaises(hub.HubError):
            hub.save_skill({"name": "../evil", "text": text})
        hub.save_skill({"name": "good-one", "text": text, "new": True})
        self.assertEqual(hub.list_skills()[0]["description"], "b")

    def test_other_websites_are_blocked(self):
        server = hub.ThreadingHTTPServer(("127.0.0.1", 0), hub.Handler)
        hub.Handler.hub, hub.Handler.port = self.hub, server.server_port
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        base = f"http://127.0.0.1:{server.server_port}"

        def status(path, headers, data=None):
            try:
                return urllib.request.urlopen(urllib.request.Request(base + path, data, headers)).status
            except urllib.error.HTTPError as error:
                error.close()
                return error.code
        token = {"X-Hub-Token": hub.TOKEN}
        self.assertEqual(status("/api/state", {}), 200)
        self.assertEqual(status("/api/state", {"Host": "evil.test"}), 403)
        self.assertEqual(status("/api/auto", {}, b"{}"), 403)
        self.assertEqual(status("/api/auto", {**token, "Origin": "https://evil.test"}, b"{}"), 403)
        self.assertEqual(status("/api/auto", token, json.dumps({"on": False}).encode()), 200)


if __name__ == "__main__":
    unittest.main()

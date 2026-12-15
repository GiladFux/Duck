"""Replay one successful run and exercise failure paths in temporary copies."""
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest

from highlands import scan_log, verify


class EvidenceTests(unittest.TestCase):
    source = None

    def setUp(self):
        if self.source is None:
            self.skipTest("Run test_highlands.py with a successful Saved/DuckQA directory")
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.output = Path(work.name)
        self.asset = json.loads((self.source / "summary.json").read_text())["staging"]
        (self.output / "report").mkdir()
        for filename in ("report/index.json", "opening.png", "belfry.png"):
            shutil.copyfile(self.source / filename, self.output / filename)
        self.report = self.output / "report/index.json"

    def test_original(self):
        self.assertEqual(len(verify(self.output, self.asset)["layouts"]), 20)
        self.assertEqual(scan_log(self.source / "game.log")["issues"], [])

    def test_no_match(self):
        self.report.write_text('{"tests": []}')
        with self.assertRaisesRegex(ValueError, "Expected one successful"):
            verify(self.output, self.asset)

    def test_missing_seed(self):
        data = json.loads(self.report.read_text(encoding="utf-8-sig"))
        test = data["tests"][0]
        test["entries"] = [e for e in test["entries"] if not e["event"]["message"].startswith("Stage 2 seed 23 ")]
        self.report.write_text(json.dumps(data))
        with self.assertRaisesRegex(ValueError, "coverage"):
            verify(self.output, self.asset)

    def test_duplicate_images(self):
        shutil.copyfile(self.output / "opening.png", self.output / "belfry.png")
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            verify(self.output, self.asset)

    def test_truncated_image(self):
        (self.output / "opening.png").write_bytes(b"\x89PNG")
        with self.assertRaisesRegex(ValueError, "1280x720"):
            verify(self.output, self.asset)

    def test_scale(self):
        self.asset["size_cm"][2] *= 100
        with self.assertRaisesRegex(ValueError, "bounds"):
            verify(self.output, self.asset)

    def test_slot_order(self):
        self.asset["slots"].reverse()
        with self.assertRaisesRegex(ValueError, "slots"):
            verify(self.output, self.asset)

    def test_replication_warnings(self):
        log = self.output / "coop.log"
        log.write_text("LogNetPackageMap: Warning: GameplayEffect /Engine/Transient.GameplayEffect_42 NOT Supported.\n"
                       "LogGameplayEffects: Error: Received PreReplicatedRemove with no UGameplayEffect def.\n"
                       "LogGameplayEffects: Warning: PostReplicatedAdd with no UGameplayEffect def.\n"
                       "LogOther: Warning: Example\n")
        self.assertEqual(len(scan_log(log)["issues"]), 3)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Provide the path to one successful Saved/DuckQA run")
    EvidenceTests.source = Path(sys.argv.pop())
    unittest.main(verbosity=2)

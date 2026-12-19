"""Local regression checks. No editor, MCP connection or build required."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import coop
from duck_platform import Toolchain
from highlands import ROOT, PROJECT
import package


class WorkflowTests(unittest.TestCase):
    def test_session(self):
        run = subprocess.run([sys.executable, "-B", ROOT / "Tools/duck_hooks.py"],
                             input='{"hook_event_name":"SessionStart"}', text=True,
                             capture_output=True, timeout=5, check=True)
        context = json.loads(run.stdout)["hookSpecificOutput"]["additionalContext"]
        self.assertIn("Follow AGENTS.md", context)
        self.assertIn("HANDOFF.md only when needed", context)
        self.assertLess(len(context), 250)
        rules = (ROOT / "AGENTS.md").read_text(encoding="utf-8")
        for guide in ("GEMINI.md", "HANDOFF.md", "AI_WORKFLOW.md",
                      "SELF_IMPROVMENT_PROMPT.md", "Tools/qa/README.md"):
            self.assertTrue((ROOT / guide).is_file())
        for phrase in ("Read on demand", "one editor operator", "3 failed repairs",
                       "SELF_IMPROVMENT_PROMPT.md", "Tools/qa/README.md"):
            self.assertIn(phrase, rules)
        self.assertIn("independent review", (ROOT / "AI_WORKFLOW.md").read_text(encoding="utf-8"))

    def test_linux(self):
        host = Toolchain(False, {})
        self.assertEqual(host.build_args(PROJECT, ROOT),
                         [Path.home() / "UnrealEngine/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh",
                          "DuckEditor", "Linux", "Development", f"-Project={PROJECT}", "-WaitMutex"])
        self.assertEqual(host.game, Path("stage/Linux/Duck/Binaries/Linux/Duck"))
        self.assertEqual(host.uat.name, "RunUAT.sh")
        self.assertEqual(host.editor.name, "UnrealEditor")

    def test_windows(self):
        host = Toolchain(True, {})
        self.assertEqual(host.engine, Path.home() / "Epic Games/UE_5.9/Engine")
        self.assertEqual(host.build_args(PROJECT, ROOT)[:3],
                         [host.engine / "Build/BatchFiles/Build.bat", "DuckEditor", "Win64"])
        self.assertEqual(host.editor, host.engine / "Binaries/Win64/UnrealEditor.exe")
        self.assertEqual(host.blender.name, "blender.exe")
        self.assertEqual(host.game, Path("stage/Windows/Duck/Binaries/Win64/Duck.exe"))

    def test_windows_launchers(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            host = Toolchain(True, {"UE_ROOT": tmp, "BLENDER_BIN": "custom/blender.exe"})
            self.assertEqual(host.blender, Path("custom/blender.exe"))
            version = folder / "Engine/Build/Build.version"
            version.parent.mkdir(parents=True)
            version.write_text('{"MajorVersion": 5, "MinorVersion": 9}')
            with patch.object(package, "HOST", host), patch.object(package, "execute") as execute:
                package.package(folder)
                args = execute.call_args.args[0]
                self.assertEqual(args[0].name, "RunUAT.bat")
                self.assertIn("-platform=Win64", args)
                self.assertIn(f"-CookOutputDir={folder / 'cook/Windows'}", args)
            with patch.object(coop, "HOST", host), patch.object(subprocess, "Popen") as start:
                coop.launch(folder, 7777, False)
                self.assertEqual(start.call_args.args[0][:3], [host.editor, PROJECT, "127.0.0.1:7777"])


if __name__ == "__main__":
    unittest.main()

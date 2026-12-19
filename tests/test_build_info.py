import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from build_info import attribution, builder_note


class ProvenanceTests(unittest.TestCase):
    def test_invalid_duplicate_and_manual(self):
        self.assertIsNone(attribution("push", "ignored", "ultra", "")[0])
        self.assertIsNone(attribution("push", None, None,
                      "AI-Requested-Model: One\nAI-Requested-Model: Two")[0])
        self.assertIsNone(attribution("workflow_dispatch", "<markup>", "ultra", "")[0])
        self.assertEqual(attribution("workflow_dispatch", "GPT-6.2 Astra", "ultra", ""),
                         ("GPT-6.2 Astra", "ultra", "manual dispatch declaration"))

    def test_uses_exact_head_and_does_not_inherit(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)

            def git(*args):
                return subprocess.check_output(["git", *args], cwd=home, text=True).strip()

            git("init", "-b", "test")
            git("config", "user.name", "Synthetic")
            git("config", "user.email", "test@example.invalid")
            git("commit", "--allow-empty", "-m", "test commit", "-m",
                "AI-Requested-Model: GPT-6.2 Astra\nAI-Requested-Effort: ultra\nAI-Builder-Note: My exact-commit test note <sample>")
            dst = home / "build-info.json"
            summary = home / "summary.md"
            cmd = [sys.executable, str(ROOT / "tools/build_info.py"), "--output", str(dst)]
            env = dict(os.environ, GITHUB_EVENT_NAME="push", GITHUB_REF="refs/heads/test",
                       GITHUB_HEAD_REF="", GITHUB_BASE_REF="", GITHUB_STEP_SUMMARY=str(summary))
            env["GITHUB_SHA"] = git("rev-parse", "HEAD")
            subprocess.run(cmd, cwd=home, env=env, check=True)
            info = json.loads(dst.read_text())
            self.assertEqual(info["commit"], env["GITHUB_SHA"])
            self.assertEqual(info["branch"], "test")
            self.assertEqual(info["code_contributor"]["requested_model"], "GPT-6.2 Astra")
            self.assertFalse(info["code_contributor"]["model_runtime_identity_verified"])
            self.assertIsNone(info["build_runner_ai"])
            self.assertIn("GPT-6.2 Astra", summary.read_text())
            self.assertEqual(info["builder_note_exact_head"], "My exact-commit test note <sample>")
            self.assertIn("test note &lt;sample&gt;", summary.read_text())
            git("commit", "--allow-empty", "-m", "unattributed commit")
            self.assertNotEqual(subprocess.run(cmd, cwd=home, env=env, capture_output=True).returncode, 0)
            env["GITHUB_SHA"] = git("rev-parse", "HEAD")
            subprocess.run(cmd, cwd=home, env=env, check=True)
            follower=json.loads(dst.read_text())
            self.assertIsNone(follower["code_contributor"]["requested_model"])
            self.assertIsNone(follower["builder_note_exact_head"])
            self.assertIsNone(builder_note("AI-Builder-Note: One\nAI-Builder-Note: Two"))

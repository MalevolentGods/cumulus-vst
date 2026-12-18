import hashlib
import subprocess
import tempfile
import unittest
from pathlib import Path

from tools.inputs import verify_files, verify_repo


class DependencyTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.file = self.root / "source.h"
        self.file.write_bytes(b"original")
        self.hashes = {"source.h": hashlib.sha256(b"original").hexdigest()}
        self.git("init", "-q")
        self.git("add", ".")
        self.git("-c", "user.name=test", "-c", "user.email=a@example.org",
                 "commit", "-qm", "fixture")
        self.rev = self.git("rev-parse", "HEAD")

    def git(self, *args):
        return subprocess.check_output(["git", "-C", self.root, *args], text=True).strip()

    def test_missing(self):
        self.file.unlink()
        with self.assertRaisesRegex(ValueError, "source.h"):
            verify_files(self.root, self.hashes)
        with self.assertRaises(ValueError):
            verify_repo(self.root, self.rev)

    def test_modified(self):
        verify_files(self.root, self.hashes)
        verify_repo(self.root, self.rev)
        self.file.write_bytes(b"modified")
        with self.assertRaisesRegex(ValueError, "source.h"):
            verify_files(self.root, self.hashes)
        with self.assertRaises(ValueError):
            verify_repo(self.root, self.rev)

    def test_wrong_revision(self):
        with self.assertRaisesRegex(ValueError, "revision"):
            verify_repo(self.root, "0" * 40)

    def test_untracked_header(self):
        (self.root / "shadow.h").touch()
        with self.assertRaises(ValueError):
            verify_repo(self.root, self.rev)

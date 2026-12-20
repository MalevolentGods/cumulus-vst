"""Prepare pinned build inputs without writing to the supplied eurorack checkout."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
LOCK = json.loads((ROOT / "cmake/inputs.json").read_text())


def git(path, *args):
    # Pinned inputs are verified byte for byte, so never convert line endings
    # (Windows runners set core.autocrlf=true globally). The -c settings also
    # reach submodule clones.
    return subprocess.check_output(["git", "--no-optional-locks", "-c", "core.autocrlf=false",
                                    "-c", "core.eol=lf", "-C", path, *args],
                                   text=True).strip()


def verify_repo(path, revision):
    if not (path / ".git").exists() or git(path, "rev-parse", "HEAD") != revision:
        raise ValueError(f"Missing repository or wrong revision at {path}")
    if git(path, "status", "--porcelain", "--ignored", "--untracked-files=all"):
        raise ValueError(f"Modified dependency at {path}")


def verify_files(root, hashes):
    for name, expected in hashes.items():
        path = root / name
        if (not path.is_file() or path.is_symlink() or
                hashlib.sha256(path.read_bytes()).hexdigest() != expected):
            raise ValueError(f"Missing or modified dependency: {path}")


def fetch(cache, name, url):
    target = cache / name
    if not target.exists():
        with tempfile.TemporaryDirectory(dir=cache) as temp:
            repo = Path(temp) / name
            subprocess.run(["git", "init", "-q", repo], check=True)
            git(repo, "remote", "add", "origin", url)
            git(repo, "fetch", "--depth=1", "origin", LOCK[name])
            git(repo, "checkout", "--detach", "FETCH_HEAD")
            if name == "sdk":
                git(repo, "submodule", "update", "--init", "--recursive",
                    "--depth=1", "--jobs=8")
            repo.rename(target)
    verify_repo(target, LOCK[name])
    return target


def prepare():
    cache = ROOT / ".cache"
    cache.mkdir(exist_ok=True)
    original = ROOT.parent.parent / "public/eurorack"
    if not (original / ".git").exists():
        original = fetch(cache, "eurorack", "https://github.com/pichenettes/eurorack.git")
    if git(original, "rev-parse", "HEAD") != LOCK["eurorack"]:
        raise ValueError("Wrong eurorack revision")
    if git(original, "ls-tree", "HEAD", "stmlib").split()[:3] != [
            "160000", "commit", LOCK["stmlib"]]:
        raise ValueError("Wrong stmlib gitlink")
    fetch(cache, "stmlib", "https://github.com/pichenettes/stmlib.git")
    sdk = fetch(cache, "sdk", "https://github.com/steinbergmedia/vst3sdk.git")
    modules = {line.split()[1]: line.split()[0] for line in
               git(sdk, "submodule", "status", "--recursive").splitlines()}
    if modules != LOCK["modules"]:
        raise ValueError("SDK submodule revision mismatch")
    for name, rev in modules.items():
        verify_repo(sdk / name, rev)

    dest = cache / "reference"
    for name, sha in LOCK["files"].items():
        root = cache if name.startswith("stmlib/") else original
        verify_files(root, {name: sha})
    if not dest.exists():
        with tempfile.TemporaryDirectory(dir=cache) as temp:
            staging = Path(temp) / "reference"
            for name in LOCK["files"]:
                root = cache if name.startswith("stmlib/") else original
                (staging / name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(root / name, staging / name)
            staging.rename(dest)
    verify_files(dest, LOCK["files"])
    if {p.relative_to(dest).as_posix() for p in dest.rglob("*") if p.is_file()} != set(LOCK["files"]):
        raise ValueError("Unexpected files in reference cache")


if __name__ == "__main__":
    prepare()

"""Content-addressed evidence. Each run owns its directory, including failed renders."""
import hashlib
import json
import platform
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def fingerprint(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()


def version(*cmd):
    try:
        return subprocess.check_output(cmd, cwd=ROOT, text=True,
                                       stderr=subprocess.DEVNULL, timeout=10).strip()
    except (OSError, subprocess.SubprocessError):
        return None


def metadata():
    names = subprocess.check_output(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z"],
        cwd=ROOT).decode().split("\0")
    files = {name: digest(ROOT/name) for name in names if name and (ROOT/name).is_file()}
    return dict(schema=1, revision=version("git", "rev-parse", "--verify", "HEAD"),
                dirty_tree_hash=fingerprint(files), candidate_hash=None,
                dependency_hash=files["cmake/inputs.json"], case_hash=files["tests/cases.json"],
                fixture_hashes={k: v for k, v in files.items() if k.startswith("tests/fixtures/")},
                toolchain=dict(python=sys.version, cmake=version("cmake", "--version"),
                               compiler=version("clang++", "--version")),
                machine=platform.machine(), os=platform.platform(), cpu=platform.processor(),
                device=None, driver=None, daw=None, settings=None, baseline_id=None)


def save(folder, report):
    report["artifacts"] = {p.relative_to(folder).as_posix(): digest(p)
                           for p in folder.rglob("*") if p.is_file()
                           and p not in (folder/"results.json", folder/"summary.txt")}
    (folder/"results.json").write_text(json.dumps(report, indent=2, allow_nan=False)+"\n")
    lines = [f"{report['profile']} {report['status']}"]
    for name, row in report["results"].items():
        lines.append(f"{name} {row['status']} {row.get('error', '')}".rstrip())
        if row["status"] != "pass":
            lines.append("  " + row["rerun"])
    (folder/"summary.txt").write_text("\n".join(lines)+"\n")

#!/usr/bin/env python3
"""GUI API version is independent of monorepo tags; revision identifies its build."""
from pathlib import Path
import subprocess
root = Path(__file__).resolve().parents[1]
version = (root / "VERSION").read_text().strip()
try:
    revision = subprocess.check_output(["git", "-C", str(root), "rev-parse", "--short=12", "HEAD"], text=True, stderr=subprocess.DEVNULL).strip()
    dirty = subprocess.run(["git", "-C", str(root), "diff", "--quiet", "HEAD", "--", "."], check=False).returncode
    print(f"{version}+{revision}" + (".dirty" if dirty else ""))
except (OSError, subprocess.CalledProcessError):
    print(version + "+archive")

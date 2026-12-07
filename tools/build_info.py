#!/usr/bin/env python3
"""Write the release provenance header: version, monorepo revision and whether nvk_GUI had uncommitted changes.

Usage: build_info.py <system> <architecture> <output>. The output is rewritten only when its content changes, so an
always-stale build rule does not recompile the plugin on every build.
"""
import json
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
system, architecture, output = sys.argv[1:4]


def git(*arguments):
    result = subprocess.run(["git", "-C", str(root), *arguments], capture_output=True, text=True)
    return result.stdout.strip() if result.returncode == 0 else None


revision = git("rev-parse", "HEAD")
tree = git("rev-parse", "HEAD^{tree}")
status = git("status", "--porcelain", "--untracked-files=normal", "--", ".")
info = {
    "schema_version": 1,
    "product_version": (root / "VERSION").read_text().strip(),
    "git_revision": revision or "unknown",
    "git_tree": tree or "unknown",
    "git_dirty": not (revision and tree and status == ""),
    "target_system": system,
    "target_architecture": architecture,
}
# A JSON string literal of ASCII JSON is also a valid C++ string literal.
marked = json.dumps("NVKGUI_BUILD_INFO:" + json.dumps(info, separators=(",", ":")))
content = f"#pragma once\n\n#define NVKGUI_BUILD_INFO_MARKED_JSON {marked}\n"
path = Path(output)
if not path.is_file() or path.read_text() != content:
    path.write_text(content)

#!/usr/bin/env python3
"""Build and run the deterministic backend smoke checks."""
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
build = subprocess.run(["cmake", "--build", "build", "--target", "TreeVisualSmoke", "-j2"], cwd=root)
if build.returncode:
    sys.exit(build.returncode)
run = subprocess.run([str(root / "build" / "TreeVisualSmoke")], cwd=root)
sys.exit(run.returncode)

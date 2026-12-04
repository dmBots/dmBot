#!/usr/bin/env python3
"""跨平台 Python demo 入口。

用法与 run_demo.sh 一致：
    python run_demo.py --demo velocity --check
    python run_demo.py --demo mit --backend dmcan --sn <SN> --amplitude 0.3
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent

# 打包布局：<pkg>/share/examples/python；源码布局：<repo>/examples/python
PACKAGE_ROOT = HERE.parent.parent.parent
SOURCE_ROOT = HERE.parent.parent
PYTHON_PATHS = [
    candidate
    for candidate in (PACKAGE_ROOT / "share" / "python", SOURCE_ROOT / "python")
    if (candidate / "dmc").is_dir()
]


def main() -> int:
    parser = argparse.ArgumentParser(add_help=True)
    parser.add_argument("--demo", choices=("velocity", "mit"), default="velocity")
    args, rest = parser.parse_known_args()

    script = HERE / ("velocity_tracking.py" if args.demo == "velocity" else "mit_sine_tracking.py")
    if not script.is_file():
        print(f"demo script not found: {script}", file=sys.stderr)
        return 2
    env = os.environ.copy()
    if PYTHON_PATHS:
        env["PYTHONPATH"] = os.pathsep.join(
            [*(str(p) for p in PYTHON_PATHS), env.get("PYTHONPATH", "")]
        ).strip(os.pathsep)
    return subprocess.call([sys.executable, str(script), *rest], env=env)


if __name__ == "__main__":
    raise SystemExit(main())

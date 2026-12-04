#!/usr/bin/env python3
"""公开 demo：速度跟踪（对应 C++ 的 cpp/velocity_tracking.cpp）。

先做装配检查（不碰硬件）：

    ./run_demo.sh --demo velocity --check

再接电机，从小目标开始：

    ./run_demo.sh --demo velocity --backend dmcan --sn <SN> \
        --motor DM4310:0x01:0x11 --target 0.2 --duration 5
"""

from __future__ import annotations

import argparse
import sys

from demo_common import (
    add_common_arguments,
    add_motor,
    make_system,
    print_library_info,
    run_loop,
)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="dm-motor-public 速度跟踪 demo")
    add_common_arguments(parser)
    parser.add_argument("--mode", default="vel", choices=["vel", "pos_vel"])
    args = parser.parse_args(argv)

    if not print_library_info():
        return 2
    if args.check:
        print("库装配正常（--check 不打开设备）")
        return 0

    system = make_system(args)
    add_motor(system, args, args.mode)

    def set_target(t: float) -> None:
        if args.mode == "vel":
            system.set_velocity("joint1", args.target)
        else:
            system.set_pos_vel("joint1", args.target, 0.5)

    return run_loop(system, args, set_target)


if __name__ == "__main__":
    raise SystemExit(main())

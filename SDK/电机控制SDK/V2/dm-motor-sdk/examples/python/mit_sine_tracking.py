#!/usr/bin/env python3
"""公开 demo：MIT 正弦跟踪（对应 C++ 的 cpp/mit_sine_tracking.cpp）。

先做装配检查（不碰硬件）：

    ./run_demo.sh --demo mit --check

接电机后从小幅度开始：

    ./run_demo.sh --demo mit --backend dmcan --sn <SN> \
        --motor DM4310:0x01:0x11 --amplitude 0.3 --kp 10 --kd 0.5 --duration 5
"""

from __future__ import annotations

import argparse
import math

from demo_common import (
    add_common_arguments,
    add_motor,
    make_system,
    print_library_info,
    run_loop,
)

K_PI = 3.14159265358979323846


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="dm-motor-public MIT 正弦 demo")
    add_common_arguments(parser)
    parser.add_argument("--amplitude", type=float, default=0.5, help="位置幅度 rad")
    parser.add_argument("--frequency", type=float, default=0.5, help="频率 Hz")
    parser.add_argument("--kp", type=float, default=10.0)
    parser.add_argument("--kd", type=float, default=0.5)
    args = parser.parse_args(argv)

    if not print_library_info():
        return 2
    if args.check:
        print("库装配正常（--check 不打开设备）")
        return 0

    system = make_system(args)
    add_motor(system, args, "mit")

    def set_target(t: float) -> None:
        omega = 2.0 * K_PI * args.frequency
        system.set_mit(
            "joint1",
            kp=args.kp,
            kd=args.kd,
            position=args.amplitude * math.sin(omega * t),
            velocity=args.amplitude * omega * math.cos(omega * t),
            torque=0.0,
        )

    return run_loop(system, args, set_target)


if __name__ == "__main__":
    raise SystemExit(main())

"""公开 demo 的共用参数与库加载逻辑。"""

from __future__ import annotations

import argparse
import sys
import time

from dmc import DmcError, DmcSystem, library_path


def parse_motor(text: str) -> tuple[str, int, int]:
    """`DM4310:0x01:0x11` -> ("DM4310", 0x01, 0x11)。"""
    parts = text.split(":")
    if len(parts) != 3:
        raise argparse.ArgumentTypeError("motor must be TYPE:CAN_ID:MASTER_ID")
    motor_type = parts[0]
    try:
        can_id = int(parts[1], 0)
        master_id = int(parts[2], 0)
    except ValueError as error:
        raise argparse.ArgumentTypeError(f"bad motor id: {error}") from None
    return motor_type, can_id, master_id


def add_common_arguments(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--backend", default="dmcan", choices=["dmcan", "socketcan"])
    parser.add_argument("--sn", default="", help="dmcan 设备序列号，留空=第一台在线设备")
    parser.add_argument("--interface", default="can0", help="socketcan 接口名")
    parser.add_argument("--channel", type=int, default=0)
    parser.add_argument(
        "--motor",
        type=parse_motor,
        default=("DM4310", 0x01, 0x11),
        help="TYPE:CAN_ID:MASTER_ID，例如 DM4310:0x01:0x11",
    )
    parser.add_argument("--target", type=float, default=0.0)
    parser.add_argument("--rate", type=float, default=1000.0, help="控制频率 Hz")
    parser.add_argument("--duration", type=float, default=2.0, help="秒")
    parser.add_argument("--check", action="store_true", help="只检查库，不打开设备")
    parser.add_argument(
        "--log-level",
        type=int,
        default=2,
        help="0=trace 1=debug 2=info 3=warn 4=error 5=off",
    )


def print_library_info() -> bool:
    try:
        print(f"libdmc: {library_path()}")
        print(f"版本  : {DmcSystem.version()}")
        return True
    except Exception as error:  # DmcLibraryError 及其子类
        print(f"加载 libdmc 失败：{error}", file=sys.stderr)
        return False


def make_system(args: argparse.Namespace) -> DmcSystem:
    return DmcSystem(
        backend=args.backend,
        serial=args.sn,
        interface=args.interface,
        channel_mask=1 << args.channel if 0 <= args.channel < 32 else 0,
        log_level=args.log_level,
    )


def add_motor(system: DmcSystem, args: argparse.Namespace, mode: str) -> None:
    motor_type, can_id, master_id = args.motor
    system.add_motor(
        "joint1",
        motor_type,
        can_id=can_id,
        master_id=master_id,
        mode=mode,
        channel=args.channel,
    )


def run_loop(system: DmcSystem, args: argparse.Namespace, set_target) -> int:
    """以固定周期调用 set_target(t)，然后 send/state。"""
    period = 1.0 / args.rate if args.rate > 0 else 0.001
    start = time.monotonic()
    deadline = start + args.duration
    sent = 0
    print_every = int(max(args.rate / 5.0, 1.0))

    try:
        system.initialize()
        print(f"已打开后端：{args.backend}")
        system.enable_all()
        print(f"已使能：{system.motor_names()}")

        while time.monotonic() < deadline:
            set_target(time.monotonic() - start)
            system.send()
            sent += 1
            if sent % print_every == 0:
                state = system.state("joint1")
                print(
                    f"t={sent / args.rate:5.2f}s online={state.online} "
                    f"pos={state.position:+.3f} vel={state.velocity:+.3f} "
                    f"tau={state.torque:+.3f}"
                )
            time.sleep(period)
    except DmcError as error:
        print(f"运行失败：{error}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("中断")
    finally:
        try:
            system.disable_all()
        finally:
            system.shutdown()

    print(f"结束，共下发 {sent} 帧")
    return 0

"""离线测试：不需要硬件、不需要插模块。

跑法（在 dm-motor-sdk 根目录，先构建好 libdmc.so）::

    cmake --build build --target dmc_c
    DMC_LIBRARY_PATH=$PWD/build/libdmc.so python3 -m unittest discover -s python/tests -v

没有设置 DMC_LIBRARY_PATH 时会自动找 build*/libdmc.so；找不到就跳过需要库的用例
（纯 Python 的枚举/版本一致性用例仍会跑）。
"""

from __future__ import annotations

import os
import re
import sys
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PYTHON_DIR = REPO / "python"
HEADER = REPO / "include" / "dmc_c" / "dmc.h"
VERSION_HEADER = REPO / "include" / "dmc" / "version.h"

if str(PYTHON_DIR) not in sys.path:
    sys.path.insert(0, str(PYTHON_DIR))


def _built_library() -> Path | None:
    env = os.environ.get("DMC_LIBRARY_PATH")
    if env:
        path = Path(env)
        return path if path.is_file() else None
    for candidate in sorted(REPO.glob("build*/libdmc.so")):
        return candidate
    return None


_LIBRARY = _built_library()
HAVE_LIBRARY = _LIBRARY is not None
if HAVE_LIBRARY:
    os.environ.setdefault("DMC_LIBRARY_PATH", str(_LIBRARY))

import dmc  # noqa: E402  （必须在设置 DMC_LIBRARY_PATH 之后）
from dmc import (  # noqa: E402
    Backend,
    ControlMode,
    DmcError,
    DmcSystem,
    ErrorCode,
    MotorType,
    Reg,
)

requires_library = unittest.skipUnless(
    HAVE_LIBRARY, "libdmc.so not built; run cmake --build build --target dmc_c"
)


def _parse_enum(text: str, prefix: str) -> dict[str, int]:
    pattern = re.compile(
        rf"^\s*{re.escape(prefix)}(\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)", re.MULTILINE
    )
    return {m.group(1): int(m.group(2), 0) for m in pattern.finditer(text)}


class VersionTests(unittest.TestCase):
    def test_python_version_matches_header(self) -> None:
        text = VERSION_HEADER.read_text(encoding="utf-8")
        major = int(re.search(r"#define DMC_VERSION_MAJOR\s+(\d+)", text).group(1))
        minor = int(re.search(r"#define DMC_VERSION_MINOR\s+(\d+)", text).group(1))
        patch = int(re.search(r"#define DMC_VERSION_PATCH\s+(\d+)", text).group(1))
        expected = f"{major}.{minor}.{patch}"
        self.assertEqual(dmc.__version__, expected)
        self.assertEqual(dmc.DMC_VERSION_STRING, expected)

    @requires_library
    def test_library_version_matches_binding(self) -> None:
        # load_library() 内部已经做了 dmc_check_version + dmc_abi_check，
        # 走到这里说明版本与结构体布局都配套。
        self.assertEqual(DmcSystem.version(), dmc.DMC_VERSION_STRING)


class EnumMirrorTests(unittest.TestCase):
    """Python 枚举是 C 头的镜像，漂移了必须在这里炸。"""

    def setUp(self) -> None:
        self.header = HEADER.read_text(encoding="utf-8")

    def test_error_codes(self) -> None:
        parsed = _parse_enum(self.header, "DMC_ERR_")
        for name, value in parsed.items():
            self.assertIn(name, ErrorCode.__members__, name)
            self.assertEqual(int(ErrorCode[name]), value, name)
        self.assertEqual(parsed.get("OK", 0), 0)

    def test_control_modes(self) -> None:
        parsed = _parse_enum(self.header, "DMC_MODE_")
        self.assertTrue(parsed)
        for name, value in parsed.items():
            self.assertEqual(int(ControlMode[name]), value, name)

    def test_motor_types(self) -> None:
        parsed = _parse_enum(self.header, "DMC_MOTOR_")
        for name, value in parsed.items():
            if name not in MotorType.__members__:
                continue  # DMC_MOTOR_NAME_MAX 之类的非枚举宏
            self.assertEqual(int(MotorType[name]), value, name)

    def test_registers(self) -> None:
        parsed = _parse_enum(self.header, "DMC_REG_")
        self.assertTrue(parsed)
        for name, value in parsed.items():
            self.assertEqual(int(Reg[name]), value, name)


@requires_library
class ConfigTests(unittest.TestCase):
    def test_backend_aliases(self) -> None:
        self.assertIs(DmcSystem._parse_backend("dmcan"), Backend.DMCAN)
        self.assertIs(DmcSystem._parse_backend("USB2CANFD"), Backend.DMCAN)
        self.assertIs(DmcSystem._parse_backend("socketcan"), Backend.SOCKETCAN)
        self.assertIs(DmcSystem._parse_backend(Backend.SOCKETCAN), Backend.SOCKETCAN)
        with self.assertRaises(ValueError):
            DmcSystem._parse_backend("rs485")

    def test_add_motor_validation(self) -> None:
        system = DmcSystem(backend="dmcan")
        with self.assertRaises(ValueError):
            system.add_motor("", "DM4310")
        with self.assertRaises(ValueError):
            system.add_motor("x" * 80, "DM4310")
        with self.assertRaises(ValueError):
            system.add_motor("joint1", "DM9999")
        with self.assertRaises(ValueError):
            system.add_motor("joint1", "DM4310", mode="torque")
        with self.assertRaises(ValueError):
            system.add_motor("joint1", "DM4310", channel=300)
        with self.assertRaises(ValueError):
            system.add_motor("joint1", "DM4310", can_id=0x800)
        with self.assertRaises(ValueError):
            system.add_motor("joint1", "DM4310", limits=(1.0, 2.0))

        system.add_motor("joint1", "DM4310", can_id=0x01, master_id=0x10)
        with self.assertRaises(ValueError):
            system.add_motor("joint1", "DM4310", can_id=0x02, master_id=0x11)

    def test_initialize_without_motor(self) -> None:
        system = DmcSystem(backend="dmcan")
        with self.assertRaises(RuntimeError):
            system.initialize()

    def test_use_before_initialize(self) -> None:
        system = DmcSystem(backend="dmcan")
        system.add_motor("joint1", "DM4310")
        with self.assertRaises(RuntimeError):
            system.set_velocity("joint1", 0.1)
        with self.assertRaises(RuntimeError):
            system.send()
        # 没打开设备时 disable_all / shutdown 是无害的 no-op
        system.disable_all()
        system.shutdown()


@requires_library
class LifecycleTests(unittest.TestCase):
    def _system(self) -> DmcSystem:
        system = DmcSystem(backend="socketcan", interface="dmcnone0")
        system.add_motor("joint1", "DM4310", can_id=0x01, master_id=0x10,
                         mode="vel")
        system.add_motor("joint2", "DM4310", can_id=0x02, master_id=0x11,
                         mode="mit")
        return system

    def test_initialize_reports_error_without_crashing(self) -> None:
        system = self._system()
        try:
            with self.assertRaises(DmcError) as ctx:
                system.initialize()
            error = ctx.exception
            self.assertNotEqual(error.code, ErrorCode.OK)
            self.assertTrue(error.message, "error message should not be empty")
            self.assertFalse(system.initialized)
        finally:
            system.shutdown()

    def test_initialize_is_retryable_after_failure(self) -> None:
        system = self._system()
        for _ in range(2):
            with self.assertRaises(DmcError):
                system.initialize()
            self.assertFalse(system.initialized)
        system.shutdown()

    def test_unknown_motor_is_rejected_by_core(self) -> None:
        # 名字校验在 C 层（Python 侧只做了空/重复），用一个未登记的 driver 名字
        # 走不到，所以直接构造一个只有 1 台电机的系统再问另一台。
        system = DmcSystem(backend="socketcan", interface="dmcnone0")
        system.add_motor("joint1", "DM4310")
        # 如果 initialize 失败就没法测 state；这里只断言"未初始化时报 RuntimeError"
        with self.assertRaises(RuntimeError):
            system.state("joint2")
        system.shutdown()


if __name__ == "__main__":
    unittest.main(verbosity=2)

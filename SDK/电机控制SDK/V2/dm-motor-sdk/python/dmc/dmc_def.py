"""dmc C ABI 的 ctypes 镜像。

**本文件的唯一职责**：把 `include/dmc_c/dmc.h` 逐字段翻译成 ctypes 结构体，
并绑定函数原型。这里不写任何业务逻辑——业务在 dmc_system.py。

改头文件时，这里的字段顺序/类型必须同步改；漏改会被 `dmc_abi_check()`
在加载库的瞬间抓出来（不是等到读到垃圾数据才发现）。
"""

from __future__ import annotations

import ctypes
import ctypes.util
import os
import sys
from enum import IntEnum
from pathlib import Path

# ---------------------------------------------------------------------------
# 版本：与 include/dmc/version.h 保持一致（发布前由 scripts/package_sdk.sh 校验）
# ---------------------------------------------------------------------------

DMC_VERSION_MAJOR = 2
DMC_VERSION_MINOR = 0
DMC_VERSION_PATCH = 0
DMC_VERSION_INT = (DMC_VERSION_MAJOR << 16) | (DMC_VERSION_MINOR << 8) | DMC_VERSION_PATCH
DMC_VERSION_STRING = f"{DMC_VERSION_MAJOR}.{DMC_VERSION_MINOR}.{DMC_VERSION_PATCH}"

DMC_STATUS_MESSAGE_MAX = 192
DMC_MOTOR_NAME_MAX = 63


# ---------------------------------------------------------------------------
# 枚举（数值必须与 dmc.h 一致）
# ---------------------------------------------------------------------------


class ErrorCode(IntEnum):
    OK = 0
    INVALID_ARGUMENT = 1
    NOT_OPEN = 2
    DEVICE_NOT_FOUND = 3
    TIMEOUT = 4
    WOULD_BLOCK = 5
    BUS_OFF = 6
    IO = 7
    UNSUPPORTED = 8
    PROTOCOL = 9
    STATE = 10
    REENTRANT = 11
    INTERNAL = 12


class Backend(IntEnum):
    SOCKETCAN = 0
    DMCAN = 1


class ControlMode(IntEnum):
    MIT = 0x000
    POS_VEL = 0x100
    VEL = 0x200
    POS_FORCE = 0x300


class MotorType(IntEnum):
    DM3507 = 0
    DM4310 = 1
    DM4310_48V = 2
    DM4340 = 3
    DM4340_48V = 4
    DM6006 = 5
    DM6248P = 6
    DM8006 = 7
    DM8009 = 8
    DM10010L = 9
    DM10010 = 10
    DMH3510 = 11
    DMH6215 = 12
    DMS3519 = 13
    DMG6220 = 14
    COUNT = 15


class Reg(IntEnum):
    UV_VALUE = 0
    KT_VALUE = 1
    OT_VALUE = 2
    OC_VALUE = 3
    ACC = 4
    DEC = 5
    MAX_SPD = 6
    MST_ID = 7
    ESC_ID = 8
    TIMEOUT = 9
    CTRL_MODE = 10
    DAMP = 11
    INERTIA = 12
    HW_VER = 13
    SW_VER = 14
    SN = 15
    NPP = 16
    RS = 17
    LS = 18
    FLUX = 19
    GR = 20
    PMAX = 21
    VMAX = 22
    TMAX = 23
    I_BW = 24
    KP_ASR = 25
    KI_ASR = 26
    KP_APR = 27
    KI_APR = 28
    OV_VALUE = 29
    GREF = 30
    DETA = 31
    V_BW = 32
    IQ_C1 = 33
    VL_C1 = 34
    CAN_BR = 35
    SUB_VER = 36
    U_OFF = 50
    V_OFF = 51
    K1 = 52
    K2 = 53
    M_OFF = 54
    DIR = 55
    P_M = 80
    XOUT = 81


# ---------------------------------------------------------------------------
# 结构体（顺序/类型必须与 dmc.h 一致）
# ---------------------------------------------------------------------------


class dmc_status_t(ctypes.Structure):
    _fields_ = [
        ("code", ctypes.c_int32),
        ("message", ctypes.c_char * DMC_STATUS_MESSAGE_MAX),
    ]


class dmc_device_desc_t(ctypes.Structure):
    _fields_ = [
        ("backend", ctypes.c_int32),
        ("interface", ctypes.c_char_p),
        ("serial", ctypes.c_char_p),
        ("channel_mask", ctypes.c_uint32),
        ("nominal_bitrate", ctypes.c_uint32),
        ("data_bitrate", ctypes.c_uint32),
        ("fd", ctypes.c_int32),
        ("brs", ctypes.c_int32),
        ("enable_termination", ctypes.c_int32),
        ("persist_config", ctypes.c_int32),
        ("low_latency", ctypes.c_int32),
        ("bitrate_settle_ms", ctypes.c_uint32),
        ("rx_priority", ctypes.c_int32),
    ]


class dmc_motor_desc_t(ctypes.Structure):
    _fields_ = [
        ("device_index", ctypes.c_int32),
        ("channel", ctypes.c_int32),
        ("name", ctypes.c_char_p),
        ("type", ctypes.c_int32),
        ("mode", ctypes.c_int32),
        ("can_id", ctypes.c_uint16),
        ("master_id", ctypes.c_uint16),
        ("has_limits", ctypes.c_int32),
        ("q_max", ctypes.c_float),
        ("dq_max", ctypes.c_float),
        ("tau_max", ctypes.c_float),
        ("rx_timeout_ms", ctypes.c_uint32),
    ]


class _MitCommand(ctypes.Structure):
    _fields_ = [
        ("kp", ctypes.c_float),
        ("kd", ctypes.c_float),
        ("position", ctypes.c_float),
        ("velocity", ctypes.c_float),
        ("torque", ctypes.c_float),
    ]


class _PosVelCommand(ctypes.Structure):
    _fields_ = [
        ("position", ctypes.c_float),
        ("velocity", ctypes.c_float),
    ]


class _VelCommand(ctypes.Structure):
    _fields_ = [("velocity", ctypes.c_float)]


class _PosForceCommand(ctypes.Structure):
    """力位混控：p_des + v_des（限速）+ i_des（电流标幺）。"""

    _fields_ = [
        ("position", ctypes.c_float),
        ("velocity_limit", ctypes.c_float),
        ("current_limit", ctypes.c_float),
    ]


class _CommandUnion(ctypes.Union):
    _fields_ = [
        ("mit", _MitCommand),
        ("pos_vel", _PosVelCommand),
        ("vel", _VelCommand),
        ("pos_force", _PosForceCommand),
    ]


class dmc_command_t(ctypes.Structure):
    _fields_ = [
        ("mode", ctypes.c_int32),
        ("u", _CommandUnion),
    ]


class dmc_motor_state_t(ctypes.Structure):
    _fields_ = [
        ("position", ctypes.c_float),
        ("velocity", ctypes.c_float),
        ("torque", ctypes.c_float),
        ("rx_count", ctypes.c_uint32),
        ("age_ms", ctypes.c_uint32),
        ("error", ctypes.c_uint32),
        ("timestamp_ns", ctypes.c_uint64),
        ("valid", ctypes.c_int32),
        ("online", ctypes.c_int32),
    ]


class dmc_bus_diagnostics_t(ctypes.Structure):
    _fields_ = [
        ("rx_frames", ctypes.c_uint64),
        ("rx_feedback", ctypes.c_uint64),
        ("rx_unknown", ctypes.c_uint64),
        ("rx_bad", ctypes.c_uint64),
        ("tx_frames", ctypes.c_uint64),
        ("tx_errors", ctypes.c_uint64),
        ("param_replies", ctypes.c_uint64),
        ("param_timeouts", ctypes.c_uint64),
    ]


class dmc_transport_stats_t(ctypes.Structure):
    _fields_ = [
        ("tx_frames", ctypes.c_uint64),
        ("tx_errors", ctypes.c_uint64),
        ("rx_frames", ctypes.c_uint64),
        ("rx_dropped", ctypes.c_uint64),
        ("bus_errors", ctypes.c_uint64),
    ]


# ---------------------------------------------------------------------------
# 库查找与加载
# ---------------------------------------------------------------------------

_LIB_NAMES = ("libdmc.so", "libdmc.so.2", "libdmc.dylib", "dmc.dll", "libdmc.dll", "libdmc.so.0")


class DmcLibraryError(RuntimeError):
    """找不到 libdmc、版本不配套、或结构体布局不匹配。"""


_lib = None
_searched: list[str] = []
_dll_directory_handles: list = []


def _candidate_dirs() -> list[Path]:
    here = Path(__file__).resolve().parent
    return [
        here / "lib",          # Windows 专用 wheel 会把 dmc.dll / dmcan.dll 放这里
        here.parent / "lib",   # python/lib
        Path.cwd() / "lib",    # 运行目录下的 lib/
        Path.cwd(),
    ]


def _prepare_windows_dll_paths(path: str) -> None:
    """Windows 上把 dmc.dll 所在目录及其依赖目录加入 DLL 搜索路径。"""
    if os.name != "nt" or not hasattr(os, "add_dll_directory"):
        return
    directories = [Path(path).parent]
    directories.extend(_candidate_dirs())
    seen: set[str] = set()
    for directory in directories:
        try:
            key = str(directory.resolve())
        except OSError:
            continue
        if key in seen or not directory.is_dir():
            continue
        seen.add(key)
        try:
            _dll_directory_handles.append(os.add_dll_directory(key))
        except OSError:
            pass


def _find_library() -> str | None:
    env = os.environ.get("DMC_LIBRARY_PATH")
    if env:
        if os.path.isfile(env):
            return env
        raise DmcLibraryError(f"DMC_LIBRARY_PATH points to a missing file: {env}")

    _searched.clear()
    for directory in _candidate_dirs():
        for name in _LIB_NAMES:
            candidate = directory / name
            _searched.append(str(candidate))
            if candidate.is_file():
                return str(candidate)

    # 交给系统搜索路径（ldconfig / DYLD_LIBRARY_PATH / PATH）
    found = ctypes.util.find_library("dmc")
    if found:
        return found
    return None


def _bind(library: ctypes.CDLL) -> None:
    c = ctypes
    s = c.POINTER(dmc_status_t)

    library.dmc_version_string.restype = c.c_char_p
    library.dmc_version_string.argtypes = []

    library.dmc_check_version.restype = c.c_int
    library.dmc_check_version.argtypes = [c.c_uint32]

    library.dmc_abi_check.restype = c.c_int32
    library.dmc_abi_check.argtypes = [c.c_size_t] * 7 + [s]

    library.dmc_set_log_level.restype = None
    library.dmc_set_log_level.argtypes = [c.c_int32]

    library.dmc_log_level.restype = c.c_int32
    library.dmc_log_level.argtypes = []

    library.dmc_system_create.restype = c.c_void_p
    library.dmc_system_create.argtypes = [
        c.POINTER(dmc_device_desc_t),
        c.c_size_t,
        c.POINTER(dmc_motor_desc_t),
        c.c_size_t,
        s,
    ]

    library.dmc_system_destroy.restype = None
    library.dmc_system_destroy.argtypes = [c.c_void_p]

    for name in (
        "dmc_system_initialize",
        "dmc_system_enable_all",
        "dmc_system_disable_all",
        "dmc_system_shutdown",
        "dmc_system_send",
    ):
        fn = getattr(library, name)
        fn.restype = c.c_int32
        fn.argtypes = [c.c_void_p, s]

    library.dmc_system_set_command.restype = c.c_int32
    library.dmc_system_set_command.argtypes = [
        c.c_void_p,
        c.c_char_p,
        c.POINTER(dmc_command_t),
        s,
    ]

    library.dmc_system_state.restype = c.c_int32
    library.dmc_system_state.argtypes = [
        c.c_void_p,
        c.c_char_p,
        c.POINTER(dmc_motor_state_t),
        s,
    ]

    library.dmc_system_is_online.restype = c.c_int32
    library.dmc_system_is_online.argtypes = [
        c.c_void_p,
        c.c_char_p,
        c.POINTER(c.c_int32),
        s,
    ]

    library.dmc_system_set_mode.restype = c.c_int32
    library.dmc_system_set_mode.argtypes = [
        c.c_void_p,
        c.c_char_p,
        c.c_int32,
        c.c_uint32,
        s,
    ]

    for name in ("dmc_system_set_zero", "dmc_system_refresh"):
        fn = getattr(library, name)
        fn.restype = c.c_int32
        fn.argtypes = [c.c_void_p, c.c_char_p, s]

    library.dmc_system_read_param.restype = c.c_int32
    library.dmc_system_read_param.argtypes = [
        c.c_void_p,
        c.c_char_p,
        c.c_int32,
        c.c_uint32,
        c.POINTER(c.c_uint32),
        s,
    ]

    library.dmc_system_write_param.restype = c.c_int32
    library.dmc_system_write_param.argtypes = [
        c.c_void_p,
        c.c_char_p,
        c.c_int32,
        c.c_uint32,
        c.c_uint32,
        s,
    ]

    library.dmc_system_motor_count.restype = c.c_size_t
    library.dmc_system_motor_count.argtypes = [c.c_void_p]

    library.dmc_system_motor_name.restype = c.c_int32
    library.dmc_system_motor_name.argtypes = [
        c.c_void_p,
        c.c_size_t,
        c.POINTER(c.c_char_p),
        s,
    ]

    library.dmc_system_transport_count.restype = c.c_size_t
    library.dmc_system_transport_count.argtypes = [c.c_void_p]

    library.dmc_system_transport_stats.restype = c.c_int32
    library.dmc_system_transport_stats.argtypes = [
        c.c_void_p,
        c.c_size_t,
        c.POINTER(dmc_transport_stats_t),
        s,
    ]

    library.dmc_system_bus_count.restype = c.c_size_t
    library.dmc_system_bus_count.argtypes = [c.c_void_p]

    library.dmc_system_bus_diagnostics.restype = c.c_int32
    library.dmc_system_bus_diagnostics.argtypes = [
        c.c_void_p,
        c.c_size_t,
        c.POINTER(dmc_bus_diagnostics_t),
        s,
    ]


def _verify(library: ctypes.CDLL) -> None:
    if not library.dmc_check_version(DMC_VERSION_INT):
        actual = library.dmc_version_string()
        actual_text = actual.decode() if actual else "unknown"
        raise DmcLibraryError(
            "libdmc version mismatch: python binding expects "
            f"{DMC_VERSION_STRING} (>= minor), library reports {actual_text}. "
            "Set DMC_LIBRARY_PATH to the libdmc shipped with this package release."
        )

    status = dmc_status_t()
    rc = library.dmc_abi_check(
        ctypes.sizeof(dmc_status_t),
        ctypes.sizeof(dmc_device_desc_t),
        ctypes.sizeof(dmc_motor_desc_t),
        ctypes.sizeof(dmc_command_t),
        ctypes.sizeof(dmc_motor_state_t),
        ctypes.sizeof(dmc_bus_diagnostics_t),
        ctypes.sizeof(dmc_transport_stats_t),
        ctypes.byref(status),
    )
    if rc != 0:
        raise DmcLibraryError(
            "libdmc ABI mismatch (bindings are out of sync with the library): "
            + _status_text(status)
        )


def _status_text(status: dmc_status_t) -> str:
    return bytes(status.message).split(b"\x00", 1)[0].decode("utf-8", "replace")


def load_library() -> ctypes.CDLL:
    """加载并自检 libdmc；结果缓存，重复调用不会重复加载。"""
    global _lib
    if _lib is not None:
        return _lib

    path = _find_library()
    if path is None:
        searched = "\n  ".join(_searched) if _searched else "(none)"
        raise DmcLibraryError(
            "cannot find libdmc.\n"
            "Searched:\n  " + searched + "\n"
            "Fix: set DMC_LIBRARY_PATH=/path/to/libdmc.so, or install the "
            "dm-motor-sdk binary package and put its lib/ on the library path."
        )

    _prepare_windows_dll_paths(path)

    try:
        library = ctypes.CDLL(path)
    except OSError as error:  # 缺 libusb 等间接依赖时也会走到这里
        if os.name == "nt":
            hint = (
                "On Windows ensure dmc.dll, dmcan.dll and libusb-1.0.dll are in "
                "the same directory, or set DMC_LIBRARY_PATH to dmc.dll."
            )
        else:
            hint = "On Linux check `ldd " + path + "`; the dmcan backend needs libusb-1.0."
        raise DmcLibraryError(f"failed to load {path}: {error}\n{hint}") from error

    _bind(library)
    _verify(library)
    _lib = library
    return library


def library_path() -> str:
    """已加载（或将要加载）的库路径，排错时打印用。"""
    load_library()
    return _lib._name  # type: ignore[attr-defined]


__all__ = [
    "Backend",
    "ControlMode",
    "DmcLibraryError",
    "ErrorCode",
    "MotorType",
    "Reg",
    "DMC_VERSION_INT",
    "DMC_VERSION_STRING",
    "dmc_bus_diagnostics_t",
    "dmc_command_t",
    "dmc_device_desc_t",
    "dmc_motor_desc_t",
    "dmc_motor_state_t",
    "dmc_status_t",
    "dmc_transport_stats_t",
    "library_path",
    "load_library",
]

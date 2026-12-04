"""dm-motor-sdk 的 Python 封装：面向业务的薄层。

只做三件事：
  1. 把 Python 的配置翻译成 C 描述数组（校验尽量前置，报错比 C 层更直白）；
  2. 把 `dmc_status_t` 翻译成异常 `DmcError`；
  3. 把命令/状态翻译成好用的 Python 对象。

不在这里重写协议或调度——那些都在 C++ 核心库里，Python 侧不做第二份。

线程约定（与 C++ 版相同）：
  - `set_command` / `send` 由同一个控制线程调用；
  - `state()` 可从任意线程调用；
  - 没有回调：收帧在库内的 RX 线程完成，Python 只轮询 `state()`。
"""

from __future__ import annotations

import ctypes
from dataclasses import dataclass
from typing import Optional, Sequence

from . import dmc_def
from .dmc_def import (
    Backend,
    ControlMode,
    DmcLibraryError,
    ErrorCode,
    MotorType,
    Reg,
)


class DmcError(RuntimeError):
    """库返回的业务错误。`code` 是 dmc_def.ErrorCode，`action` 是出错的动作。"""

    def __init__(self, code: int, message: str, action: str = "") -> None:
        self.code = int(code)
        self.message = message
        self.action = action
        try:
            name = ErrorCode(self.code).name
        except ValueError:
            name = f"UNKNOWN({self.code})"
        text = f"{action}: {name}" if action else name
        super().__init__(f"{text}: {message}" if message else text)


@dataclass(frozen=True)
class MotorState:
    """一次状态快照。数值单位见 docs/protocol.md（rad / rad/s / N·m）。"""

    position: float = 0.0
    velocity: float = 0.0
    torque: float = 0.0
    error: int = 0
    timestamp_ns: int = 0
    rx_count: int = 0
    age_ms: int = 0
    valid: bool = False
    online: bool = False


def _decode(raw: bytes) -> str:
    return raw.split(b"\x00", 1)[0].decode("utf-8", "replace")


_MODE_ALIASES = {
    "mit": ControlMode.MIT,
    "pos_vel": ControlMode.POS_VEL,
    "posvel": ControlMode.POS_VEL,
    "vel": ControlMode.VEL,
    "velocity": ControlMode.VEL,
    "pos_force": ControlMode.POS_FORCE,
    "posforce": ControlMode.POS_FORCE,
}


def _as_mode(value) -> ControlMode:
    if isinstance(value, ControlMode):
        return value
    if isinstance(value, str):
        try:
            return _MODE_ALIASES[value.strip().lower()]
        except KeyError:
            raise ValueError(
                f"unknown control mode: {value!r}; "
                f"expected one of {sorted(_MODE_ALIASES)}"
            ) from None
    return ControlMode(int(value))


def _as_motor_type(value) -> MotorType:
    if isinstance(value, MotorType):
        return value
    if isinstance(value, str):
        try:
            return MotorType[value.strip().upper()]
        except KeyError:
            names = [m.name for m in MotorType if m is not MotorType.COUNT]
            raise ValueError(
                f"unknown motor type: {value!r}; expected one of {names}"
            ) from None
    return MotorType(int(value))


def _as_reg(value) -> Reg:
    if isinstance(value, Reg):
        return value
    if isinstance(value, str):
        try:
            return Reg[value.strip().upper()]
        except KeyError:
            raise ValueError(f"unknown register: {value!r}") from None
    return Reg(int(value))


@dataclass
class _MotorSpec:
    name: str
    type: MotorType
    can_id: int
    master_id: int
    mode: ControlMode
    channel: int
    device: int
    limits: Optional[tuple[float, float, float]]
    rx_timeout_ms: int


class DmcSystem:
    """一个系统 = 一组设备 + 若干通道上的电机。

    典型用法::

        with DmcSystem(backend="dmcan", serial="", channel_mask=0x1) as sys:
            sys.add_motor("joint1", "DM4310", can_id=0x01, master_id=0x11,
                          mode="vel")
            sys.initialize()
            sys.enable_all()
            sys.set_velocity("joint1", 0.2)
            sys.send()
            print(sys.state("joint1"))
    """

    def __init__(
        self,
        backend="dmcan",
        *,
        serial: str = "",
        interface: str = "can0",
        channel_mask: int = 0,
        nominal_bitrate: int = 1_000_000,
        data_bitrate: int = 5_000_000,
        fd: bool = True,
        brs: bool = True,
        enable_termination: bool = True,
        persist_config: bool = False,
        low_latency: bool = True,
        bitrate_settle_ms: int = 1300,
        rx_priority: int = 0,
        log_level: Optional[int] = None,
    ) -> None:
        self._lib = dmc_def.load_library()
        if log_level is not None:
            self.set_log_level(log_level)

        self._backend = self._parse_backend(backend)
        self._device = {
            "interface": interface,
            "serial": serial,
            "channel_mask": channel_mask,
            "nominal_bitrate": nominal_bitrate,
            "data_bitrate": data_bitrate,
            "fd": fd,
            "brs": brs,
            "enable_termination": enable_termination,
            "persist_config": persist_config,
            "low_latency": low_latency,
            "bitrate_settle_ms": bitrate_settle_ms,
            "rx_priority": rx_priority,
        }
        self._motor_specs: list[_MotorSpec] = []
        self._handle: Optional[int] = None
        self._initialized = False

    # ------------------------------------------------------------------ 配置
    @staticmethod
    def _parse_backend(backend) -> Backend:
        if isinstance(backend, Backend):
            return backend
        text = str(backend).strip().lower()
        if text in ("dmcan", "usb", "usb2canfd", "usb2can"):
            return Backend.DMCAN
        if text in ("socketcan", "socket", "can"):
            return Backend.SOCKETCAN
        raise ValueError(
            f"unknown backend: {backend!r}; expected 'dmcan' or 'socketcan'"
        )

    def add_motor(
        self,
        name: str,
        motor_type,
        *,
        can_id: int = 0x01,
        master_id: int = 0x11,
        mode="mit",
        channel: int = 0,
        device: int = 0,
        limits: Optional[Sequence[float]] = None,
        rx_timeout_ms: int = 20,
    ) -> None:
        """登记一台电机。必须在 `initialize()` 之前调用完。

        `limits` 不填就用型号默认限幅（q_max/dq_max/tau_max）。
        """
        if not name or len(name) > dmc_def.DMC_MOTOR_NAME_MAX:
            raise ValueError(f"motor name must be 1..{dmc_def.DMC_MOTOR_NAME_MAX} chars")
        if any(spec.name == name for spec in self._motor_specs):
            raise ValueError(f"duplicate motor name: {name}")
        if device < 0:
            raise ValueError("device index must be >= 0")
        if not (0 <= channel <= 255):
            raise ValueError("channel must be in 0..255")
        if not (0 <= can_id <= 0x7FF):
            raise ValueError("can_id must be in 0..0x7FF")
        if not (0 <= master_id <= 0x7FF):
            raise ValueError("master_id must be in 0..0x7FF")

        limit_tuple = None
        if limits is not None:
            if len(limits) != 3:
                raise ValueError("limits must be (q_max, dq_max, tau_max)")
            limit_tuple = (float(limits[0]), float(limits[1]), float(limits[2]))
            if limit_tuple[0] <= 0 or limit_tuple[1] <= 0 or limit_tuple[2] <= 0:
                raise ValueError("limits must be positive")

        self._motor_specs.append(
            _MotorSpec(
                name=name,
                type=_as_motor_type(motor_type),
                can_id=int(can_id),
                master_id=int(master_id),
                mode=_as_mode(mode),
                channel=int(channel),
                device=int(device),
                limits=limit_tuple,
                rx_timeout_ms=int(rx_timeout_ms),
            )
        )

    # -------------------------------------------------------------- 生命周期
    def _build(self) -> tuple:
        device = dmc_def.dmc_device_desc_t()
        device.backend = int(self._backend)
        device.interface = self._device["interface"].encode() if self._backend == Backend.SOCKETCAN else None
        device.serial = self._device["serial"].encode() if self._backend == Backend.DMCAN else None
        device.channel_mask = int(self._device["channel_mask"])
        device.nominal_bitrate = int(self._device["nominal_bitrate"])
        device.data_bitrate = int(self._device["data_bitrate"])
        device.fd = 1 if self._device["fd"] else 0
        device.brs = 1 if self._device["brs"] else 0
        device.enable_termination = 1 if self._device["enable_termination"] else 0
        device.persist_config = 1 if self._device["persist_config"] else 0
        device.low_latency = 1 if self._device["low_latency"] else 0
        device.bitrate_settle_ms = int(self._device["bitrate_settle_ms"])
        device.rx_priority = int(self._device["rx_priority"])

        devices = (dmc_def.dmc_device_desc_t * 1)(device)

        motors = (dmc_def.dmc_motor_desc_t * len(self._motor_specs))()
        for index, spec in enumerate(self._motor_specs):
            desc = motors[index]
            desc.device_index = spec.device
            desc.channel = spec.channel
            desc.name = spec.name.encode()
            desc.type = int(spec.type)
            desc.mode = int(spec.mode)
            desc.can_id = spec.can_id
            desc.master_id = spec.master_id
            desc.has_limits = 1 if spec.limits else 0
            if spec.limits:
                desc.q_max, desc.dq_max, desc.tau_max = spec.limits
            desc.rx_timeout_ms = spec.rx_timeout_ms
        return devices, motors

    def initialize(self) -> None:
        """打开后端并配置通道。成功后电机仍处于失能状态。"""
        if self._handle is not None:
            raise RuntimeError("already initialized")
        if not self._motor_specs:
            raise RuntimeError("no motor added; call add_motor() first")

        devices, motors = self._build()
        status = dmc_def.dmc_status_t()
        handle = self._lib.dmc_system_create(
            devices, 1, motors, len(self._motor_specs), ctypes.byref(status)
        )
        if not handle:
            raise DmcError(status.code, _decode(status.message), "create")
        self._handle = handle

        rc = self._lib.dmc_system_initialize(handle, ctypes.byref(status))
        if rc != 0:
            self._lib.dmc_system_destroy(handle)
            self._handle = None
            raise DmcError(rc, _decode(status.message), "initialize")
        self._initialized = True

    def enable_all(self) -> None:
        self._call("enable_all")

    def disable_all(self) -> None:
        # 没打开设备时视作 no-op：上层 finally 里无条件调用不会炸。
        if self._handle is None:
            return
        self._call("disable_all", allow_uninitialized=True)

    def shutdown(self) -> None:
        """失能、关设备、释放句柄。可重复调用。"""
        handle, self._handle = self._handle, None
        self._initialized = False
        if handle is None:
            return
        status = dmc_def.dmc_status_t()
        self._lib.dmc_system_shutdown(handle, ctypes.byref(status))
        self._lib.dmc_system_destroy(handle)

    close = shutdown

    # ---------------------------------------------------------------- 控制
    def set_command(self, name: str, command) -> None:
        """设置目标值（入队），真正上线由 `send()` 触发。"""
        handle = self._require_ready()
        if not isinstance(command, dmc_def.dmc_command_t):
            raise TypeError("command must be dmc_command_t; use set_mit/set_velocity/...")
        status = dmc_def.dmc_status_t()
        rc = self._lib.dmc_system_set_command(
            handle, name.encode(), ctypes.byref(command), ctypes.byref(status)
        )
        if rc != 0:
            raise DmcError(rc, _decode(status.message), f"set_command({name})")

    def send(self) -> None:
        self._call("send")

    def set_mit(
        self,
        name: str,
        kp: float,
        kd: float,
        position: float,
        velocity: float = 0.0,
        torque: float = 0.0,
    ) -> None:
        command = dmc_def.dmc_command_t()
        command.mode = int(ControlMode.MIT)
        command.u.mit.kp = float(kp)
        command.u.mit.kd = float(kd)
        command.u.mit.position = float(position)
        command.u.mit.velocity = float(velocity)
        command.u.mit.torque = float(torque)
        self.set_command(name, command)

    def set_pos_vel(self, name: str, position: float, velocity: float) -> None:
        command = dmc_def.dmc_command_t()
        command.mode = int(ControlMode.POS_VEL)
        command.u.pos_vel.position = float(position)
        command.u.pos_vel.velocity = float(velocity)
        self.set_command(name, command)

    def set_velocity(self, name: str, velocity: float) -> None:
        command = dmc_def.dmc_command_t()
        command.mode = int(ControlMode.VEL)
        command.u.vel.velocity = float(velocity)
        self.set_command(name, command)

    def set_pos_force(
        self,
        name: str,
        position: float,
        velocity_limit: float = 0.0,
        current_limit: float = 0.0,
    ) -> None:
        """力位混控（模式 0x300）。

        `velocity_limit` 是限速（rad/s，0~100），`current_limit` 是电流限幅的
        标幺值（0~1.0，等于实际电流 ÷ 电机 Imax）——两者都不是目标值。
        超范围会被编码层截断到边界。
        """
        command = dmc_def.dmc_command_t()
        command.mode = int(ControlMode.POS_FORCE)
        command.u.pos_force.position = float(position)
        command.u.pos_force.velocity_limit = float(velocity_limit)
        command.u.pos_force.current_limit = float(current_limit)
        self.set_command(name, command)

    def state(self, name: str) -> MotorState:
        handle = self._require_ready(allow_uninitialized=True)
        out = dmc_def.dmc_motor_state_t()
        status = dmc_def.dmc_status_t()
        rc = self._lib.dmc_system_state(
            handle, name.encode(), ctypes.byref(out), ctypes.byref(status)
        )
        if rc != 0:
            raise DmcError(rc, _decode(status.message), f"state({name})")
        return MotorState(
            position=out.position,
            velocity=out.velocity,
            torque=out.torque,
            error=out.error,
            timestamp_ns=out.timestamp_ns,
            rx_count=out.rx_count,
            age_ms=out.age_ms,
            valid=bool(out.valid),
            online=bool(out.online),
        )

    def is_online(self, name: str) -> bool:
        handle = self._require_ready(allow_uninitialized=True)
        out = ctypes.c_int32()
        status = dmc_def.dmc_status_t()
        rc = self._lib.dmc_system_is_online(
            handle, name.encode(), ctypes.byref(out), ctypes.byref(status)
        )
        if rc != 0:
            raise DmcError(rc, _decode(status.message), f"is_online({name})")
        return bool(out.value)

    def set_mode(self, name: str, mode, timeout_ms: int = 200) -> None:
        handle = self._require_ready()
        value = int(_as_mode(mode))
        status = dmc_def.dmc_status_t()
        rc = self._lib.dmc_system_set_mode(
            handle, name.encode(), value, int(timeout_ms), ctypes.byref(status)
        )
        if rc != 0:
            raise DmcError(rc, _decode(status.message), f"set_mode({name})")

    def set_zero(self, name: str) -> None:
        handle = self._require_ready()
        status = dmc_def.dmc_status_t()
        rc = self._lib.dmc_system_set_zero(
            handle, name.encode(), ctypes.byref(status)
        )
        if rc != 0:
            raise DmcError(rc, _decode(status.message), f"set_zero({name})")

    def refresh(self, name: str) -> None:
        handle = self._require_ready()
        status = dmc_def.dmc_status_t()
        rc = self._lib.dmc_system_refresh(
            handle, name.encode(), ctypes.byref(status)
        )
        if rc != 0:
            raise DmcError(rc, _decode(status.message), f"refresh({name})")

    # ---------------------------------------------------------------- 参数
    def read_param(self, name: str, reg, timeout_ms: int = 50) -> int:
        """读寄存器原始位模式（uint32）。浮点寄存器需要自己解码。"""
        handle = self._require_ready()
        value = ctypes.c_uint32()
        status = dmc_def.dmc_status_t()
        rc = self._lib.dmc_system_read_param(
            handle,
            name.encode(),
            int(_as_reg(reg)),
            int(timeout_ms),
            ctypes.byref(value),
            ctypes.byref(status),
        )
        if rc != 0:
            raise DmcError(rc, _decode(status.message), f"read_param({name})")
        return int(value.value)

    def write_param(self, name: str, reg, bits: int, timeout_ms: int = 50) -> None:
        handle = self._require_ready()
        status = dmc_def.dmc_status_t()
        rc = self._lib.dmc_system_write_param(
            handle,
            name.encode(),
            int(_as_reg(reg)),
            int(bits) & 0xFFFFFFFF,
            int(timeout_ms),
            ctypes.byref(status),
        )
        if rc != 0:
            raise DmcError(rc, _decode(status.message), f"write_param({name})")

    # ---------------------------------------------------------------- 诊断
    def motor_names(self) -> list[str]:
        handle = self._require_ready(allow_uninitialized=True)
        count = self._lib.dmc_system_motor_count(handle)
        names: list[str] = []
        status = dmc_def.dmc_status_t()
        for index in range(count):
            raw = ctypes.c_char_p()
            rc = self._lib.dmc_system_motor_name(
                handle, index, ctypes.byref(raw), ctypes.byref(status)
            )
            if rc != 0:
                raise DmcError(rc, _decode(status.message), "motor_names")
            names.append(raw.value.decode() if raw.value else "")
        return names

    def diagnostics(self) -> dict:
        """总线与传输层计数。每次调用都会重新取一次快照。"""
        handle = self._require_ready(allow_uninitialized=True)
        status = dmc_def.dmc_status_t()

        transports = []
        for index in range(self._lib.dmc_system_transport_count(handle)):
            stats = dmc_def.dmc_transport_stats_t()
            rc = self._lib.dmc_system_transport_stats(
                handle, index, ctypes.byref(stats), ctypes.byref(status)
            )
            if rc != 0:
                raise DmcError(rc, _decode(status.message), "diagnostics")
            transports.append(
                {
                    "tx_frames": stats.tx_frames,
                    "tx_errors": stats.tx_errors,
                    "rx_frames": stats.rx_frames,
                    "rx_dropped": stats.rx_dropped,
                    "bus_errors": stats.bus_errors,
                }
            )

        buses = []
        for index in range(self._lib.dmc_system_bus_count(handle)):
            stats = dmc_def.dmc_bus_diagnostics_t()
            rc = self._lib.dmc_system_bus_diagnostics(
                handle, index, ctypes.byref(stats), ctypes.byref(status)
            )
            if rc != 0:
                raise DmcError(rc, _decode(status.message), "diagnostics")
            buses.append(
                {
                    "rx_frames": stats.rx_frames,
                    "rx_feedback": stats.rx_feedback,
                    "rx_unknown": stats.rx_unknown,
                    "rx_bad": stats.rx_bad,
                    "tx_frames": stats.tx_frames,
                    "tx_errors": stats.tx_errors,
                    "param_replies": stats.param_replies,
                    "param_timeouts": stats.param_timeouts,
                }
            )
        return {"transports": transports, "buses": buses}

    # ---------------------------------------------------------------- 杂项
    @staticmethod
    def set_log_level(level: int) -> None:
        dmc_def.load_library().dmc_set_log_level(int(level))

    @staticmethod
    def log_level() -> int:
        return int(dmc_def.load_library().dmc_log_level())

    @staticmethod
    def version() -> str:
        lib = dmc_def.load_library()
        raw = lib.dmc_version_string()
        return raw.decode() if raw else ""

    @property
    def initialized(self) -> bool:
        return self._initialized

    def _require_ready(self, allow_uninitialized: bool = False) -> int:
        if self._handle is None:
            raise RuntimeError("system is not initialized; call initialize() first")
        if not allow_uninitialized and not self._initialized:
            raise RuntimeError("system is not initialized; call initialize() first")
        return self._handle

    def _call(self, name: str, allow_uninitialized: bool = False) -> None:
        handle = self._require_ready(allow_uninitialized=allow_uninitialized)
        status = dmc_def.dmc_status_t()
        function = getattr(self._lib, f"dmc_system_{name}")
        rc = function(handle, ctypes.byref(status))
        if rc != 0:
            raise DmcError(rc, _decode(status.message), name)

    def __enter__(self) -> "DmcSystem":
        return self

    def __exit__(self, exc_type, exc, tb) -> None:
        self.shutdown()


__all__ = [
    "DmcError",
    "DmcLibraryError",
    "DmcSystem",
    "MotorState",
    "Backend",
    "ControlMode",
    "MotorType",
    "Reg",
    "ErrorCode",
]

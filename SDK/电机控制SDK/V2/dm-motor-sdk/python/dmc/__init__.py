"""dm-motor-sdk 的 Python 封装（ctypes，无编译依赖）。

分层：

    dmc_sdk (本包，纯 Python)
        └── libdmc.so   ← C ABI，见 include/dmc_c/dmc.h
              └── libdmc_*.a / C++ 核心（协议 / 调度 / 传输）
                    └── libdmcan.so / SocketCAN

所以 Python 侧**不做协议实现**：所有编解码、使能事务、RX 线程都在 C++ 核心里，
保证 C++ 客户和 Python 客户的行为逐帧一致。

安装（离线）：`pip install dmc_sdk-0.1.0-py3-none-any.whl`
原生库：用 dm-motor-sdk 二进制包里的 `lib/libdmc.so`，或设 `DMC_LIBRARY_PATH`。
"""

from .dmc_def import (
    Backend,
    ControlMode,
    DMC_VERSION_INT,
    DMC_VERSION_STRING,
    DmcLibraryError,
    ErrorCode,
    MotorType,
    Reg,
    dmc_command_t,
    library_path,
)
from .dmc_system import DmcError, DmcSystem, MotorState

__version__ = DMC_VERSION_STRING

__all__ = [
    "Backend",
    "ControlMode",
    "DMC_VERSION_INT",
    "DMC_VERSION_STRING",
    "DmcError",
    "DmcLibraryError",
    "DmcSystem",
    "ErrorCode",
    "MotorState",
    "MotorType",
    "Reg",
    "__version__",
    "dmc_command_t",
    "library_path",
]

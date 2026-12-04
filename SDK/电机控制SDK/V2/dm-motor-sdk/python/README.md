# dmc_sdk — Python 封装

达妙电机控制 SDK 的 Python 绑定：**纯 ctypes，无编译依赖**，底层是 C ABI 库 `libdmc`。

Python 侧不重写协议——所有帧编解码、使能事务、RX 线程都在 C++ 核心里完成，
所以 Python 侧和 C++ 侧的行为逐帧一致，不存在"两份实现慢慢漂移"的问题。

## 版本对应

| Python 包 | 对应 libdmc | 说明 |
| --- | --- | --- |
| **2.0.0** | **2.0.0** | 当前版本：分层 SDK 2.0 |
| 0.3.2 | 0.3.2 | MIT 许可证 + 二进制/源码包说明 |
| 0.3.1 | 0.3.1 | 文档修正（清理未提供的框架适配表述） |
| 0.3.0 | 0.3.0 | Windows 10/11 x64（MSVC）支持 |
| 0.2.0 | 0.2.0 | 仓库扁平化（SDK 根目录 + examples） |
| 0.1.7 | 0.1.7 | 文档一致性修正 |
| 0.1.6 | 0.1.6 | 仓库根 README / 许可证补齐 |
| 0.1.5 | 0.1.5 | 发布树清理（移除 SDK_V2.0） |
| 0.1.4 | 0.1.4 | 交付包补齐（LICENSE/README/aarch64）、`--check` |
| 0.1.3 | 0.1.3 | 修复 SocketCAN 收帧后 shutdown 死锁 |
| 0.1.2 | 0.1.2 | 补全力位混控控制帧（p_des + v_des×100 + i_des×10000） |
| 0.1.1 | 0.1.1 | 修复参数应答与 master_id 同 ID 的 bug；默认 `master_id=0x11` |
| 0.1.0 | 0.1.0 | 首版，只覆盖 C++ 版已有的能力 |

## Windows wheel

Windows 包使用平台专用 wheel：

```text
dmc_sdk-<ver>-py3-none-win_amd64.whl
```

它同样是纯 Python ctypes，但 wheel 内包含：

```text
dmc/lib/dmc.dll
dmc/lib/dmcan.dll
dmc/lib/libusb-1.0.dll
```

加载时 `dmc_def.py` 会调用 `os.add_dll_directory()` 把 `dmc/lib` 加入 DLL 搜索路径。
安装了 wheel 后不需要再手动设置 `PATH`；如果使用外部 `dmc.dll`，设置
`DMC_LIBRARY_PATH` 指向该文件即可。详见 [`docs/windows.md`](../docs/windows.md)。

包在加载库时会做两道自检，不配套**直接报错**，不会静默读到错位数据：

1. `dmc_check_version()`：主版本必须相同、次版本不得低于绑定；
2. `dmc_abi_check()`：逐个结构体比对尺寸，不一致时点名是哪个结构体。

## 环境要求

- Python **3.9+**（3.8 未实测；用了 `from __future__ import annotations`，理论上 3.8 可用）
- `libdmc.so`（Linux/macOS）或 `dmc.dll`（Windows，Windows wheel 已内置）
- dmcan 后端额外需要 `libusb-1.0`（一般 `apt install libusb-1.0-0`）
- 设备权限：见 [快速上手](../docs/quickstart.md) 的 udev 部分

## 安装

```bash
pip install dmc_sdk-2.0.0-py3-none-any.whl        # 离线，不联网
# 或
pip install --target ./vendor dmc_sdk-2.0.0-py3-none-any.whl
```

Linux/macOS wheel 是 `py3-none-any`，任意架构都能装；Windows 包是
`py3-none-win_amd64`，内含 `dmc.dll`、`dmcan.dll`、`libusb-1.0.dll`。
两者都是纯 Python ctypes，不需要编译。

## 原生库怎么放（重要）

SDK 按下面的顺序找 `libdmc`，命中第一个就用：

1. 环境变量 **`DMC_LIBRARY_PATH`**（给完整文件路径，最明确，推荐）；
2. 包内 `dmc/lib/`（把库拷进包时用）；
3. 当前程序目录下的 `lib/`；
4. 当前程序目录；
5. 系统搜索路径（`ldconfig` / `LD_LIBRARY_PATH` / `DYLD_LIBRARY_PATH`）。

```bash
export DMC_LIBRARY_PATH=/opt/dm-motor-sdk/lib/libdmc.so
python3 -c "import dmc; print(dmc.library_path(), dmc.DmcSystem.version())"
```

> `libdmc.so` 依赖同一目录下的 `libdmcan.so`，交付包里两者放在一起，别拆散。

## 快速开始

```python
from dmc import DmcSystem

with DmcSystem(backend="dmcan", serial="", channel_mask=0x1) as system:
    system.add_motor("joint1", "DM4310", can_id=0x01, master_id=0x11, mode="vel")
    system.initialize()          # 打开设备、配通道（电机仍未使能）
    system.enable_all()

    system.set_velocity("joint1", 0.2)
    system.send()                # 真正上线

    state = system.state("joint1")
    print(state.position, state.velocity, state.online)
```

SocketCAN 换一个后端名即可，上层代码不变：

```python
with DmcSystem(backend="socketcan", interface="can0") as system:
    system.add_motor("joint1", "DM4310", can_id=0x01, master_id=0x11, mode="mit")
    system.initialize()
    ...
    system.set_mit("joint1", kp=10.0, kd=0.5, position=0.5)
    system.send()
```

命令行示例见 [`../examples/python/velocity_tracking.py`](../examples/python/velocity_tracking.py)：

```bash
python3 ../examples/python/velocity_tracking.py --check           # 只检查库装配，不碰硬件
python3 ../examples/python/velocity_tracking.py --backend dmcan --motor DM4310:0x01:0x11 \
        --mode vel --target 0.2 --rate 1000 --duration 5
```

## API 地图

| 想做的事 | 接口 |
| --- | --- |
| 选后端 / 设备参数 | `DmcSystem(backend=..., serial=..., interface=..., channel_mask=..., fd=..., brs=...)` |
| 登记电机 | `add_motor(name, type, can_id=..., master_id=..., mode=..., channel=..., limits=...)` |
| 打开 / 关闭 | `initialize()`、`enable_all()`、`disable_all()`、`shutdown()`、`with` 语句 |
| 下发目标 | `set_velocity()`、`set_pos_vel()`、`set_mit()`、`set_pos_force()`，然后 `send()` |
| 读状态 | `state(name)` → `MotorState`；`is_online(name)` |
| 切模式 / 置零 / 刷新 | `set_mode(name, "vel")`、`set_zero(name)`、`refresh(name)` |
| 读写寄存器 | `read_param(name, "PMAX")`、`write_param(name, "PMAX", bits)` |
| 诊断 | `diagnostics()` → `{"transports": [...], "buses": [...]}`、`motor_names()` |
| 日志 | `DmcSystem.set_log_level(2)`（0=trace … 5=off） |

`mode` 接受 `"mit" / "pos_vel" / "vel" / "pos_force"` 或 `ControlMode` 枚举；
型号接受 `"DM4310"` 这类字符串或 `MotorType`；寄存器接受 `"PMAX"` 或 `Reg.PMAX`。

## 错误模型

所有库错误都抛 `DmcError`，三个字段：

```python
try:
    system.enable_all()
except DmcError as error:
    print(error.action)    # "enable_all"
    print(error.code)      # dmc.ErrorCode.STATE / TIMEOUT / ...
    print(error.message)   # 库里的英文原文，含具体电机名
```

Python 层自己的问题（参数拼错、没 `initialize()` 就发命令）抛 `ValueError` /
`RuntimeError`——这类错误在调用库之前就该拦住，不会占用一次系统调用。

## 线程模型

- `send()` / `set_*()` 由**同一个控制线程**调用（和 C++ 版一致）；
- `state()` / `is_online()` 可以从任意线程调用；
- 没有回调入 Python：收帧在库内 RX 线程完成并更新状态，Python 侧轮询即可。
  这样不会把 GIL 卷进实时路径，也不需要担心"回调里抛异常"。

需要 1 kHz 以上的闭环时，建议用 C++ 侧 `ControlLoop`，Python 只做监督/配置。

## 测试（不需要硬件）

```bash
cd ..
cmake --build build --target dmc_c
DMC_LIBRARY_PATH=$PWD/build/libdmc.so python3 -m unittest discover -s python/tests -v
```

覆盖：版本一致性、枚举镜像（Python ↔ `dmc.h`）、配置校验、`initialize` 失败路径、
未初始化保护。**不覆盖**真机使能与收发——那需要接电机，见 C++ 侧的
`velocity_tracking` / `mit_sine_tracking`。

## 常见问题

**`cannot find libdmc`**：设 `DMC_LIBRARY_PATH` 到完整文件路径；报错信息里会列出
所有搜过的位置。

**`failed to load ... libusb-1.0.so.0: cannot open shared object file`**：
装 `libusb-1.0`，或确认 `libusb` 与 `libdmc` 在同一目录（macOS/Windows 走这条）。

**`libdmc version mismatch`**：wheel 与 `libdmc.so` 不是同一次发布的，换配套的那份。

**`ABI mismatch on dmc_motor_state_t`**：绑定比库旧（或反过来），同上。

**`DmcError: initialize: DEVICE_NOT_FOUND`**：dmcan 没插设备 / SN 写错；socketcan
是接口名写错或 `can0` 没 UP（`scripts/setup_can.sh can0 1000000 5000000`）。

**`DmcError: enable_all: TIMEOUT`**：电机没上电、CAN 线没接、`can_id`/`master_id`
与电机里存的不一致。先用 `read_param("joint1", "CTRL_MODE")` 验证链路通不通。

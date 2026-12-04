# 达妙电机分层控制 SDK · 客户快速上手（v2.0.0）

本文面向第一次拿到 `dm-motor-sdk` 的 Linux 客户，目标是 **30 分钟内完成“设备检查 → 单电机转起来 → 集成到自己的工程”**。
Windows 用户见 [`windows.md`](windows.md)。

> **不需要源码的客户请直接使用二进制包**（文件名不带 `-src`）。
> 二进制包解压后运行 `./bin/...`，不需要 CMake；源码包才需要编译。

---

## 1. 交付物

二进制包（Linux x86_64 / aarch64）解压后：

```
dm-motor-sdk-2.0.0-linux-<arch>/
├── README.txt            # 包内快速说明
├── LICENSE
├── THIRD_PARTY_NOTICES.md
├── include/dmc/          # C++ 公共头（app / driver / transport）+ version.h
├── include/dmc_c/        # C ABI 头（dmc.h），Python / C / 其它语言用
├── include/dmcan/        # 达妙模块 SDK 头文件
├── lib/
│   ├── libdmc_*.a        # C++ 静态库
│   ├── libdmc.so         # C ABI 共享库（Python 绑定的后端）
│   ├── libdmcan.so       # USB2CANFD 设备 SDK
│   └── cmake/dmc/        # find_package(dmc) 配置
├── bin/
│   ├── velocity_tracking
│   ├── mit_sine_tracking
│   ├── dev_info
│   └── transport_check
├── share/python/
│   └── dmc_sdk-2.0.0-py3-none-any.whl   # Python 包（纯 ctypes，无编译依赖）
├── share/dm-motor-sdk/
│   ├── udev/99-dmcan.rules
│   └── scripts/setup_can.sh
└── share/doc/dm-motor-sdk/
    ├── README.md
    ├── quickstart.md
    ├── CHANGELOG.md
    ├── architecture.md
    ├── protocol.md
    ├── python.md
    ├── troubleshooting.md
    └── windows.md
```

aarch64 包为交叉编译产物，适用于 Orin 等目标；源码包用于自行编译。

**选哪个入口**：C++ 工程用 `include/dmc` + `lib/libdmc_*.a`；Python（或任何非 C++
语言）用 `share/python` 的 wheel + `lib/libdmc.so`。两者背后是同一份实现。

---

## 2. 环境要求

- Linux（SocketCAN 后端仅 Linux；dmcan 后端支持 USB2CANFD）
- 硬件：达妙 USB2CANFD 模块（单路 / 双路 / 四路），**V2 固件**（V2.0.0 及以上，
  构建标识要求见 `dev_info --backend dmcan` 输出）
- 使用 SocketCAN 后端需先安装达妙提供的 SocketCAN 驱动，请联系达妙技术支持获取
- x86_64 或 aarch64
- 运行 dmcan 后端需要 `libusb-1.0`
- 自行编译需要 CMake ≥ 3.16、C++17 编译器

---

## 3. 5 分钟检查

### 3.1 看设备/接口

```bash
# dmcan：只枚举，不打开设备
./bin/dev_info --backend dmcan

# socketcan：检查 can0 是否存在/UP
./bin/dev_info --backend socketcan --interface can0
```

### 3.2 只打开后端，不转电机

```bash
# dmcan：配置 1M/5M 并打开通道，但不注册电机、不发控制帧
./bin/transport_check --backend dmcan \
  --sn <你的设备SN> --channel-mask 0x1
```

预期输出：

```text
opened: dmcan:<SN> channels=1 fd=yes
stats: tx=0 tx_err=0 rx=0 rx_drop=0 bus_err=0
closed
```

> `transport_check` 会修改设备**运行期**波特率（1M/5M），不写 flash；断电/拔插恢复上次保存配置。

---

## 4. 第一次让电机转（安全步骤）

### 4.1 dmcan

```bash
# 1) udev 权限（只需一次）
sudo cp share/dm-motor-sdk/udev/99-dmcan.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger

# 2) 零速使能测试：电机进入速度模式、目标 0，2 秒后自动失能
./bin/velocity_tracking \
  --backend dmcan --sn <你的设备SN> --channel 0 \
  --motor DM4310:0x01:0x11 \
  --mode vel --target 0 --rate 1000 --duration 2

# 3) 确认无误后给一个小目标
./bin/velocity_tracking \
  --backend dmcan --sn <你的设备SN> --channel 0 \
  --motor DM4310:0x01:0x11 \
  --mode vel --target 0.2 --rate 1000 --duration 5
```

### 4.2 SocketCAN

需先安装达妙提供的 SocketCAN 驱动（联系达妙技术支持获取），接口出现后再配置：

```bash
./share/dm-motor-sdk/scripts/setup_can.sh can0 1000000 5000000

./bin/velocity_tracking \
  --backend socketcan --interface can0 \
  --motor DM4310:0x01:0x11 \
  --mode vel --target 0 --rate 1000 --duration 2
```

### 4.3 MIT 正弦

```bash
./bin/mit_sine_tracking \
  --backend dmcan --sn <SN> --channel 0 \
  --motor DM4310:0x01:0x11 \
  --amplitude 0.5 --frequency 0.5 --kp 10 --kd 0.5 \
  --duration 5
```

> 首次调试务必架空电机、从小幅度/低增益开始。`set_zero`/MIT 大增益可能导致剧烈运动。

---

## 5. 集成到自己的工程

### 5.1 安装到固定前缀（推荐）

```bash
sudo cmake --install . --prefix /opt/dmc
```

如果拿到的是二进制包，解压目录本身就是一个可用的前缀，可直接 `CMAKE_PREFIX_PATH` 指向它。

### 5.2 CMake

```cmake
list(APPEND CMAKE_PREFIX_PATH /opt/dmc)
find_package(dmc 2.0 REQUIRED)

add_executable(my_robot main.cpp)
target_link_libraries(my_robot PRIVATE
    dmc::app
    dmc::transport_socketcan   # 用 dmcan 换成 dmc::transport_dmcan
)
```

### 5.3 最小代码

```cpp
#include <dmc/app/motor_system.hpp>
#include <dmc/driver/damiao_types.hpp>
#include <chrono>
#include <iostream>
#include <thread>

int main() {
    using namespace dmc;

    app::SystemConfig config;
    app::DeviceConfig device;
    device.transport.backend   = transport::Backend::Dmcan;
    device.transport.serial    = "<SN>";
    device.transport.fd        = true;

    driver::MotorConfig motor;
    motor.name      = "joint1";
    motor.type      = driver::MotorType::DM4310;
    motor.mode      = driver::ControlMode::Vel;
    motor.can_id    = 0x01;
    motor.master_id = 0x11;

    app::ChannelConfig channel;
    channel.channel = 0;
    channel.motors.push_back(motor);
    device.channels.push_back(std::move(channel));
    config.devices.push_back(std::move(device));

    app::MotorSystem system(std::move(config));

    auto status = system.initialize();
    if (!status) {
        std::cerr << "initialize: " << status.message << "\n";
        return 1;
    }
    status = system.enable_all();
    if (!status) {
        std::cerr << "enable: " << status.message << "\n";
        return 1;
    }

    for (int i = 0; i < 2000; ++i) {
        system.set_command("joint1", driver::VelCommand{0.0f});
        system.send();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    system.disable_all();
    system.shutdown();
    return 0;
}
```

### 5.4 运行时库路径

- SocketCAN 后端不需要额外动态库。
- dmcan 后端需要 `libdmcan.so`。如果安装到非系统目录，给自己的可执行文件加 RPATH：
  ```cmake
  set_target_properties(my_robot PROPERTIES
      BUILD_RPATH "/opt/dmc/lib"
      INSTALL_RPATH "/opt/dmc/lib")
  ```
  或运行时 `export LD_LIBRARY_PATH=/opt/dmc/lib:$LD_LIBRARY_PATH`。

### 5.5 Python 接入

不需要 CMake，也不需要编译——wheel 是纯 ctypes：

```bash
pip install share/python/dmc_sdk-2.0.0-py3-none-any.whl
export DMC_LIBRARY_PATH=/opt/dmc/lib/libdmc.so    # 指到解压包里的 libdmc.so
```

```python
from dmc import DmcSystem

with DmcSystem(backend="dmcan", channel_mask=0x1) as system:
    system.add_motor("joint1", "DM4310", can_id=0x01, master_id=0x11, mode="vel")
    system.initialize()
    system.enable_all()
    system.set_velocity("joint1", 0.2)
    system.send()
    print(system.state("joint1"))
```

先自检装配是否正常（不碰硬件）：`python3 -c "import dmc; print(dmc.library_path(), dmc.DmcSystem.version())"`。
完整说明见 `share/doc/dm-motor-sdk/python.md` 与 Python 包内 README。

---

## 6. 配置要点

| 字段 | 说明 |
| --- | --- |
| `MotorConfig::can_id` | 电机 CAN ID，控制帧发往 `can_id + mode`；必须 ≤ `0x4FF` |
| `MotorConfig::master_id` | 反馈帧 ID，默认 `0x11` |
| `MotorConfig::mode` | `mit` / `pos_vel` / `vel` / `pos_force` |
| `TransportConfig::backend` | `SocketCan` 或 `Dmcan` |
| `TransportConfig::serial` | dmcan 设备 SN，空 = 第一台在线设备 |
| `ChannelConfig::channel` | dmcan 通道 0/1/…；SocketCAN 固定 0 |
| `TransportConfig::enable_termination` | dmcan 软件 120Ω，默认开 |
| `MotorConfig::rx_timeout_ms` | 反馈超时，默认 20 ms |

一个 `DeviceConfig` = 一台物理设备；双路/四路设备用多个 `ChannelConfig`，不要拆成多个 `DeviceConfig`。

---

## 7. 常见问题

| 现象 | 处理 |
| --- | --- |
| `interface not found: can0` | 未安装达妙 SocketCAN 驱动（联系达妙技术支持获取），或未执行 `setup_can.sh`；确认接口存在且 UP |
| `Permission denied` | 安装 `99-dmcan.rules`，重新插拔设备 |
| 使能后无反馈 / bus-off | 检查 5 Mbps + 120Ω 终端电阻 |
| `parameter read timeout` | 确认电机上电、`can_id`/`master_id` 正确、模式匹配 |
| `dmcan device with serial not found` | `dev_info --backend dmcan` 查 SN |
| `libdmcan.so: cannot open` | 设置 `LD_LIBRARY_PATH` 或 RPATH |
| 1kHz 抖动大 | 降低打印频率；可用 `ControlLoop` 的绝对时间调度 |

完整排障见 `share/doc/dm-motor-sdk/troubleshooting.md`。

---

## 8. 验收清单

1. `dev_info --backend dmcan` 能看到 SN 和固件版本。
2. `transport_check` 能打开/关闭，`stats` 无错误。
3. `velocity_tracking --target 0` 能零速使能并自动失能。
4. 小目标速度跟踪方向正确、反馈连续。
5. 同一份业务代码只改配置即可从 SocketCAN 切到 dmcan。
6. 3 台电机 1kHz 连续 30 分钟，无参数超时、无 bus-off。
7. Ctrl+C 后电机失能、进程正常退出。

---

## 9. 反馈问题时请附上

```bash
uname -a
ldd ./bin/velocity_tracking
./bin/dev_info --backend dmcan
./bin/transport_check --backend dmcan --sn <SN> --channel-mask 0x1
```

以及：电机型号、`can_id`/`master_id`、波特率、终端电阻情况、完整日志。

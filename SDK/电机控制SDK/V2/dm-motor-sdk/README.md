# dm-motor-sdk

达妙电机分层控制 SDK：**应用层 → 驱动层 → 传输层**。传输层可在
`socketcan` 与 `dmcan`（USB 转 CANFD 模块 SDK）之间切换，上层业务代码不变。

> **硬件与固件**：本 SDK 适配 **达妙 USB2CANFD 模块（单路 USB2CANFD_S / 双路
> USB2CANFD_D / 四路 LinkX4C）的 V2 固件**。固件需 **V2.0.0 及以上**，
> 用 `dev_info --backend dmcan`
> 可读出型号、版本号与构建标识，低于要求请先升级模块固件。

当前版本：`2.0.0`。支持 **C++（源码/二进制集成）**、**Python（ctypes，无编译依赖）**，
以及 **Windows 10/11 x64（MSVC）** 构建支持。

---



| 情况 | 下载包 | 是否需要编译 |
| --- | --- | --- |
| 只想运行 demo / 验证硬件 / 直接集成 | `dm-motor-public-<ver>-linux-<arch>.tar.gz` 或 `dm-motor-sdk-<ver>-linux-<arch>.tar.gz` | **不需要**，解压后直接用 `bin/` |
| 要修改 SDK 源码 / 换工具链 / 交叉编译 | `dm-motor-sdk-<ver>-src.tar.gz` | **需要**，按“源码构建”编译 |

> **不需要源码请直接下载不带 `-src` 的二进制包。**
> 二进制包里已经有编译好的 `bin/`、`lib/`、`include/`，不需要 CMake，也不会生成 `build/`。

---

按你用的语言进入：

| 语言 | 入口文档 | 交付形态 |
| --- | --- | --- |
| **C / C++** | 本文 + [`docs/quickstart.md`](docs/quickstart.md) + [`docs/architecture.md`](docs/architecture.md) | 头文件 + 静态库 + `libdmc`（C ABI）+ CMake 包（`dmc::app` 等），见二进制包 `lib/` 与 `include/` |
| **C ABI（任何语言都能调）** | [`include/dmc_c/dmc.h`](include/dmc_c/dmc.h) + [`docs/python.md`](docs/python.md) §3 | `libdmc.so`（Linux，soname `libdmc.so.2`）/ `dmc.dll`（Windows），纯 C 接口、不透明句柄、定长 POD |
| **Python** | [`python/README.md`](python/README.md) | Linux `dmc_sdk-2.0.0-py3-none-any.whl`；Windows 专用 `py3-none-win_amd64` wheel（内置 DLL） |
| **Windows** | [`docs/windows.md`](docs/windows.md) | MSVC x64：`dmc.dll` + `dmcan.dll` + `libusb-1.0.dll`，`py3-none-win_amd64` wheel |



---

## 1. 特点

- **三层单向依赖**：`app -> driver -> transport`，驱动层不认识具体后端。
- **两个可插拔后端**：Linux SocketCAN（需安装达妙提供的 SocketCAN 驱动，联系达妙技术支持获取）、达妙 `libdmcan` 2.1.0。
- **一份实现两种语言**：C++ 是本体，Python 通过 `libdmc`（纯 C ABI）调用同一份代码，
  不存在"Python 里再写一遍协议"，也没有编译依赖。
- **协议与 IO 分离**：MIT/位置速度/速度/位置力矩的编解码是纯函数，可脱机单测。
- **错误模型统一**：所有接口返回 `dmc::Status`（C 侧是 `dmc_error_code_t` +
  `dmc_status_t`），库内不 `exit()`、不抛异常到边界外。
- **线程边界清晰**：传输层自有 RX 线程；控制线程只做 `set_command/send/state`。
- **无全局可变状态**：多设备、多通道、多电机由 `MotorSystem` 组合。
- **默认电机 ID**：`can_id = 0x01`，`master_id = 0x11`。
- **版本单一真源**：`include/dmc/version.h`；库/头/Python 包不配套时启动即报错，
  结构体尺寸由 `dmc_abi_check()` 逐个校验。

---

## 2. 目录

```
dm-motor-sdk/              # 仓库根 = SDK
├── include/dmc/
│   ├── core/          Status / Log / Time
│   ├── transport/     CanFrame / ICanTransport / Config / Factory
│   ├── driver/        达妙协议编解码、电机状态、总线调度
│   ├── app/           MotorSystem / ControlLoop
│   └── version.h      版本唯一真源
├── include/dmc_c/     C ABI 头（dmc.h），C++/Python/C#/Rust 共用
├── src/               对应实现；src/c/ 是 C ABI 桥接
├── python/            Python 包（ctypes 镜像 + 业务薄层 + 测试）
├── examples/
│   ├── cpp/           velocity_tracking / mit_sine_tracking
│   └── python/        对应的 Python demo + run_demo.sh
├── tools/             dev_info / transport_check
├── tests/             protocol / bus（MockTransport）/ c_api（C 编译器冒烟）
├── third_party/dmcan/ 头文件 + Linux x86_64/arm64 + Windows MSVC 库
├── docs/              quickstart / architecture / protocol / troubleshooting / python / windows
├── cmake/             CMake 包配置 + 交叉工具链
├── scripts/           打包 / CAN 配置 / udev
├── packaging/         包内 README 等打包素材
├── CHANGELOG.md       变更记录
└── CMakeLists.txt
```

### 分层职责

```
┌──────────────────────────────────────────────┐
│ app：MotorSystem / ControlLoop               │
│ 组合根、生命周期、命令分发、周期循环          │
└──────────────────┬───────────────────────────┘
                   │ Command / MotorState / Status
┌──────────────────▼───────────────────────────┐
│ driver：DamiaoBus / DamiaoMotor / protocol   │
│ 达妙语义、帧编解码、参数事务、使能/模式切换   │
└──────────────────┬───────────────────────────┘
                   │ CanFrame
┌──────────────────▼───────────────────────────┐
│ transport：ICanTransport                     │
│ SocketCanTransport / DmcanTransport          │
└──────────────────────────────────────────────┘
```

依赖规则：

1. `transport` 不 include `driver/app`。
2. `driver` 只 include `transport` 的接口和帧结构。
3. `app` 只 include `driver` + `transport` 接口/工厂。
4. 具体后端只在 `dmc_transport_factory` 里链接。
5. 上层框架适配包只依赖 `app`，不依赖具体后端。

---

## 3. 构建

要求：

- CMake ≥ 3.16
- C++17 编译器（本机验证 gcc 11.4）；构建 `test_c_api` 还需要 C 编译器
- Linux（SocketCAN / dmcan 后端）；Windows 10/11 x64 + MSVC 见 [`docs/windows.md`](docs/windows.md)
- `libusb-1.0`（dmcan 后端运行时依赖）
- dmcan 头文件/库已放在 `third_party/dmcan/`
- Python 3.9+（只跑 `python/` 测试与打包时需要）

```bash
cd dm-motor-sdk
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Windows（VS 2022 x64）：

```powershell
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 `
  -DDMC_WITH_SOCKETCAN=OFF -DDMC_WITH_DMCAN=ON
cmake --build build-win --config Release --parallel
```

常用选项：

| 选项 | 默认 | 说明 |
| --- | --- | --- |
| `DMC_WITH_SOCKETCAN` | ON | 构建 Linux SocketCAN 后端；Windows 强制 OFF |
| `DMC_WITH_DMCAN` | ON | 构建 dmcan 后端 |
| `DMC_BUILD_EXAMPLES` | ON | 构建示例 |
| `DMC_BUILD_TESTS` | ON | 构建单测 |

只做 SocketCAN 时可以关掉 dmcan，避免链接 `libdmcan.so`：

```bash
cmake -S . -B build -DDMC_WITH_DMCAN=OFF
```

产物：

| 文件 | 作用 |
| --- | --- |
| `libdmc_core.a` | 日志/基础类型 |
| `libdmc_driver.a` | 达妙协议与总线 |
| `libdmc_app.a` | `MotorSystem` / `ControlLoop` |
| `libdmc_transport_socketcan.a` | SocketCAN 后端 |
| `libdmc_transport_dmcan.a` | dmcan 后端 |
| `libdmc_transport_factory.a` | 按配置创建后端 |
| `libdmc.so` | **C ABI 共享库**：Python / 其它语言 / 纯 C 都用它 |
| `velocity_tracking` | 速度跟踪示例 |
| `mit_sine_tracking` | MIT 正弦跟踪示例 |
| `dev_info` | 设备/接口检查工具（只枚举，不打开设备） |
| `transport_check` | 只打开/配置后端，不注册电机、不使能 |

---

## 4. 快速开始

### 4.1 先确认设备和接口

```bash
# 查看 dmcan 设备（不需要打开设备）
./build/dev_info --backend dmcan

# 查看 SocketCAN 接口状态
./build/dev_info --backend socketcan --interface can0

# 只打开/配置 dmcan 后端（不会使能电机、不会发控制帧）
./build/transport_check --backend dmcan \
  --sn <你的设备SN> --channel-mask 0x1
```

SocketCAN 后端依赖**达妙提供的 SocketCAN 驱动**，请联系达妙技术支持获取并安装；
驱动加载出接口后，再由系统配置（需要 root）：

```bash
sudo ip link set can0 up type can bitrate 1000000 dbitrate 5000000 fd on
```

dmcan 只需要 udev 权限（见第 9 节）。

### 4.2 SocketCAN 速度跟踪

默认电机：`DM4310`、`can_id=0x01`、`master_id=0x11`。

```bash
./build/velocity_tracking \
  --backend socketcan --interface can0 \
  --motor DM4310:0x01:0x11 \
  --mode vel --target 0.5 --rate 1000 --duration 5
```

### 4.3 dmcan 速度跟踪（同一份业务代码）

```bash
./build/velocity_tracking \
  --backend dmcan --sn <你的设备SN> --channel 0 \
  --motor DM4310:0x01:0x11 \
  --mode vel --target 0.5 --rate 1000 --duration 5
```

`--sn` 省略时使用第一台在线设备。双路设备用 `--channel 1` 选第二路。

`transport_check` 会下发 1 Mbps / 5 Mbps 并等固件重载，然后使能所选通道；它**不会**注册
电机、不会发控制帧、不会使能电机。默认不改软件 120Ω，需要时加 `--termination`。
不加 `--save` 类的落盘操作，重启/拔插后设备回到上次保存的配置。

### 4.4 MIT 正弦跟踪

```bash
./build/mit_sine_tracking \
  --backend socketcan --interface can0 \
  --motor DM4310:0x01:0x11 \
  --amplitude 1.0 --frequency 0.5 --kp 20 --kd 1 --rate 1000 --duration 10
```

---

## 5. 集成到自己的 C++ 工程

### 5.1 安装与 CMake

```bash
cmake --install build --prefix /opt/dmc
```

```cmake
list(APPEND CMAKE_PREFIX_PATH /opt/dmc)
find_package(dmc 2.0 REQUIRED)

add_executable(my_robot main.cpp)
target_link_libraries(my_robot PRIVATE
    dmc::app
    dmc::transport_socketcan   # dmcan 就换成 dmc::transport_dmcan
)
```

`dmc::app` 会通过 `dmc_transport_factory` 带上前端编译进来的后端；如果两个后端都构建了，
两个都能用。使用 dmcan 后端时，运行时需要让动态加载器找到 `libdmcan.so`：
把它所在目录加入 `LD_LIBRARY_PATH`，或给自己的可执行文件设置 RPATH。

只使用源码树、不安装时：

```cmake
add_subdirectory(path/to/dm-motor-sdk)
target_link_libraries(my_robot PRIVATE dmc::app)
```

### 5.2 最小代码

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
    device.transport.backend         = transport::Backend::SocketCan;
    device.transport.interface       = "can0";
    device.transport.fd              = true;
    device.transport.nominal_bitrate = 1'000'000;
    device.transport.data_bitrate    = 5'000'000;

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

    for (int i = 0; i < 3000; ++i) {
        system.set_command("joint1", driver::VelCommand{0.5f});
        system.send();

        const auto state = system.state("joint1");
        if (state.valid) {
            // 你自己的控制/记录逻辑
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    system.disable_all();
    system.shutdown();
    return 0;
}
```

### 5.3 从 SocketCAN 切到 dmcan：只改配置

```cpp
// socketcan
device.transport.backend   = transport::Backend::SocketCan;
device.transport.interface = "can0";

// dmcan
device.transport.backend   = transport::Backend::Dmcan;
device.transport.serial    = "你的设备SN";
device.transport.enable_termination = true;
```

`initialize / enable_all / set_command / send / state / shutdown` 都不变。

### 5.4 多电机

```cpp
for (const auto& m : motors) {
    system.set_command(m.name, driver::VelCommand{target});
}
system.send();  // 一个周期发一次
```

### 5.5 多通道（dmcan 双路/四路）

一个 `DeviceConfig` 对应一台设备，下面挂多个 `ChannelConfig`：

```cpp
app::ChannelConfig ch0;
ch0.channel = 0;
ch0.motors.push_back(motor_a);

app::ChannelConfig ch1;
ch1.channel = 1;
ch1.motors.push_back(motor_b);

device.channels = {ch0, ch1};
```

`MotorSystem` 会在 `transport.open()` 之前把所有通道的 RX handler 注册好。

### 5.6 Python 怎么接

Python 不需要 CMake，装 wheel + 指一下 `libdmc` 就行：

```bash
pip install share/python/dmc_sdk-2.0.0-py3-none-any.whl
export DMC_LIBRARY_PATH=/opt/dm-motor-sdk/lib/libdmc.so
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

底层就是同一份 `libdmc`，所以行为、错误码、线程约定和 C++ 完全一致；
细节见 [`python/README.md`](python/README.md) 与设计约定 [`docs/python.md`](docs/python.md)。

---

## 6. API 分层

| 想做什么 | 用哪层 | 接口 |
| --- | --- | --- |
| 让电机转、读状态、跑控制循环 | app | `MotorSystem`、`ControlLoop`、`Command`、`MotorState` |
| 读写寄存器、精细时序、故障注入 | driver | `DamiaoBus::read_param/write_param`、`set_mode` |
| 接新硬件（PCAN/Vector 等） | transport | 实现 `ICanTransport`，通过 `MotorSystem` 的工厂注入 |

自定义后端注入（不修改核心三层）：

```cpp
auto my_transport = std::make_shared<MyPcanTransport>(...);

app::MotorSystem system(std::move(config),
    [my_transport](const transport::TransportConfig&) {
        return Result<std::shared_ptr<transport::ICanTransport>>(my_transport);
    });
```

`MotorSystem` 常用方法：

```cpp
Status initialize();
Status enable_all();
Status disable_all();
Status set_command(const std::string& motor, const Command& command);
Status send();
Status set_mode(const std::string& motor, ControlMode mode, timeout = 200ms);
Status set_zero(const std::string& motor);
Status refresh(const std::string& motor);
MotorState state(const std::string& motor) const;
bool is_online(const std::string& motor) const;
Result<std::uint32_t> read_param(const std::string& motor, Reg reg,
                                 std::chrono::milliseconds timeout = 50ms);
Status write_param(const std::string& motor, Reg reg, std::uint32_t bits,
                   std::chrono::milliseconds timeout = 50ms);
SystemDiagnostics diagnostics() const;
void shutdown() noexcept;
```

命令类型（`driver::Command` 是 `std::variant`）：

```cpp
driver::MitCommand      { kp, kd, position, velocity, torque };
driver::PosVelCommand   { position, velocity };
driver::VelCommand      { velocity };
driver::PosForceCommand { position, velocity_limit, current_limit };  // 力位混控：后两个是限速/电流限幅
```

---

## 7. 运行时约定

- `MotorSystem::initialize()` 负责：创建后端 → 建总线 → 注册 RX → 打开后端。
- `initialize()` **不会自动使能**；使能必须显式调用 `enable_all()`。
- `set_command()` 只入队；`send()` 才真正发。一个控制周期内先设置所有电机，再调用一次
  `send()`。
- `set_command()`/`send()` 由同一个控制线程调用；`state()` 可从任意线程调用。
- `shutdown()` 幂等，顺序是：停循环 → 失能 → 关后端（join RX）→ 清对象。
- 库不安装信号处理器；示例里的 Ctrl+C 处理由示例自己完成。
- 不在 RX 回调里做阻塞操作；库内部也禁止在回调里调用 `read_param/write_param`，
  会返回 `Reentrant`。

---

## 8. 测试

```bash
ctest --test-dir build --output-on-failure
```

当前覆盖：

- `test_protocol`：MIT 位打包、速度/位置速度帧、使能帧、16 位 CAN ID 参数应答、
  反馈解析、寄存器类型。
- `test_bus`：`MockTransport` 下的使能序列、模式切换回读、速度命令、反馈注入、
  参数超时、重复 `master_id` 校验、失能序列。
- `test_c_abi`：**用 C 编译器**编译 `dmc.h`，验证 C ABI 的版本/结构体尺寸/错误码/
  配置校验与"打开失败不崩溃"。
- `python/tests`：Python 侧版本一致性、枚举镜像（Python ↔ `dmc.h`）、配置校验、
  未初始化保护。跑法：

  ```bash
  DMC_LIBRARY_PATH=$PWD/build/libdmc.so \
      python3 -m unittest discover -s python/tests -v
  ```

没有硬件时也可以全绿。SocketCAN 的 `vcan` / dmcan 外部回环测试需要现场环境，后续补。

---

## 9. 现场准备

### 9.1 dmcan udev 权限

```bash
sudo tee /etc/udev/rules.d/99-dmcan.rules >/dev/null <<'EOF'
SUBSYSTEM=="usb", ATTR{idVendor}=="34b7", ATTR{idProduct}=="6877", MODE="0666"
SUBSYSTEM=="usb", ATTR{idVendor}=="34b7", ATTR{idProduct}=="6632", MODE="0666"
EOF
sudo udevadm control --reload-rules
sudo udevadm trigger
```

### 9.2 终端电阻

5 Mbps 数据段下，总线末端必须有 120Ω。dmcan 新硬件支持软件开关，默认打开
（`TransportConfig::enable_termination = true`）；如果总线上别处已经有两个 120Ω，
把它设为 `false`。

### 9.3 波特率

- SocketCAN：需先安装达妙提供的 SocketCAN 驱动（联系达妙技术支持获取）；
  接口由系统 `ip link` 配置，SDK 只检查接口并按配置收发。
- dmcan：SDK 下发后等待固件重载（默认 1.3 s），再使能通道。

### 9.4 固件版本

本 SDK 适配 **USB2CANFD 的 V2 固件**（V2.0.0 及以上）。`dev_info --backend dmcan`
会打印固件版本/构建标识；低于达妙要求的最低构建号时，请先升级固件。

---

## 10. 已知限制

- SocketCAN 后端仅 Linux。dmcan 后端自带 Linux x86_64/arm64 与 Windows MSVC x64 库；
  其他平台请从达妙模块 SDK 获取对应平台的 `libdmcan`，放到
  `third_party/dmcan/lib/`，并调整 CMake 的库路径。
- Windows 支持 MSVC x64 + dmcan 后端，Windows 10/11 x64 测试已通过。
- 首版没有其他框架适配，也没有 YAML 配置；配置用 C++ 结构体 + 命令行。
- 没有内置轨迹生成、命令看门狗、参数持久化封装；这些属于应用层策略。
- `can_id` 必须 ≤ `0x4FF`：控制帧 ID 是 `can_id + 0x300`，要落在 11 位标准帧范围内。
- 双路/四路 dmcan 设备必须放在**同一个** `DeviceConfig` 下，用不同 `ChannelConfig`；
  不要把同一台设备拆成两个 `DeviceConfig`（会重复打开）。
- 已完成单电机实机验证：dmcan（USB2CANFD_S）与 SocketCAN（Linux `can0`）上的
  速度、MIT、位置速度、力位混控；多电机/长时间组合建议按现场配置再做验收。
  单元测试使用 `MockTransport`。

---

## 11. 协议与扩展

- 帧格式、MIT 位打包、RID 类型：见 [`docs/protocol.md`](docs/protocol.md)。
- 分层/线程/错误模型：见 [`docs/architecture.md`](docs/architecture.md)。
- 现场排障：见 [`docs/troubleshooting.md`](docs/troubleshooting.md)。
- Windows 构建/打包：见 [`docs/windows.md`](docs/windows.md)。

第三方 `libdmcan` 版本为 2.1.0，启动时用 `dmcan_check_version(DMCAN_VERSION_INT)`
校验头文件与库是否配套。升级时替换 `third_party/dmcan/include/dmcan/` 与
`third_party/dmcan/lib/` 即可。

---

## 12. 许可证

本项目自有代码采用 **MIT License**，见 [`LICENSE`](LICENSE)。

`third_party/dmcan` 中的 `libdmcan`、`libusb-1.0` 等第三方组件**不适用 MIT**，
仍按各自原始条款分发；详见 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)。

# 排障手册

## 1. 通用检查顺序

1. `dev_info` 能否看到设备/接口？
2. 后端 `open()` 是否成功？错误信息里的 `message` 会直接说明原因。
3. 使能后是否收到反馈？`state("motor").valid / online / age_ms` 是多少？
4. 总线错误计数是否增长？`diagnostics()` 里的 `tx_errors`、`bus_errors`、`param_timeouts`。

---

## 2. SocketCAN

> SocketCAN 后端依赖**达妙提供的 SocketCAN 驱动**；接口 `can0` 不存在时，先确认驱动已
> 安装并加载（请联系达妙技术支持获取）。

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| 接口列表里没有 `can0` | 未安装/未加载达妙 SocketCAN 驱动 | 联系达妙技术支持获取驱动并安装 |
| `interface not found: can0` | 接口不存在/未 up | `sudo ip link set can0 up type can bitrate 1000000 dbitrate 5000000 fd on` |
| `bind(can0) failed` | 接口被别的进程占用/权限 | `ip link show can0`，确认没有其它 socketcan 程序独占 |
| 发送成功但无反馈 | 波特率/终端电阻不对，或电机 ID 不匹配 | 确认 5 Mbps + 120Ω；用 `candump`（can-utils）看总线上是否有反馈 |
| `socketcan TX buffer is full` | 总线拥堵/`txqueuelen` 太小 | 降频、减少同周期帧数、调大 `txqueuelen` |
| `CAN_RAW_FD_FRAMES is not supported` | 内核不支持 CAN FD | 升级内核，或改用经典 CAN（在 C++ 配置中设 `TransportConfig::fd=false`；示例 CLI 未暴露 `--fd`） |

启动示例：

```bash
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 1000000 dbitrate 5000000 fd on
sudo ip link set can0 up
ip -details link show can0
```

## 3. dmcan

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `no dmcan device found` | 没插设备/驱动未加载/udev 权限 | `lsusb` 看 VID `34b7`；安装 udev 规则 |
| `dmcan device with serial not found` | SN 写错/设备被拔 | `dev_info --backend dmcan` 查 SN |
| `dmcan_device_open failed (dmcan=...)` | 设备被其它进程占用/UART 抢占 | 关闭串口助手；SDK 已 `set_uart_auto_open(false)` |
| `enable_channel failed` | 波特率下发失败导致通道不可用 | 重新下发波特率并 `enable_channel`，检查固件版本 |
| 开 120Ω 失败 | 通道未使能/硬件不支持软件电阻 | 确认在 `enable_channel` 之后；老硬件用物理开关 |
| 使能后无反馈、TEC 涨到 248 | 缺 120Ω 或数据段波特率不对 | 检查终端电阻/确认 5M；看 `bus_state` 是否 bus-off |
| `libdmcan version does not match` | 头文件与库不配套 | 用 `third_party/dmcan` 同版本的头和库 |

dmcan 的关键顺序（SDK 已封装，排障时用来对照）：

```
find_devices -> set_uart_auto_open(false) -> subscribe -> open
  -> set_baudrate -> 等 1.3s 重载 -> enable_channel
  -> enable_can_res -> save_param(可选)
```

## 4. 参数事务

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `parameter read timeout` | 电机未上电/ID 不对/模式不对 | 用 `read_param(CTRL_MODE)` 看是否能回；确认 `can_id`/`master_id` |
| `CTRL_MODE readback mismatch` | 写模式未生效/回包串包 | 降低总线负载；确认电机固件支持该模式 |
| 参数应答匹配不到（CAN ID > 15） | 旧例程用 `payload[0] & 0x0F` | 本 SDK 已改为完整 16 位；确认没有混用旧代码 |
| 多电机同时读参数串包 | 旧实现全局单标志 | 本 SDK 按 `(can_id, RID)` 匹配；不要绕过 `DamiaoBus` 直接发参数帧 |

## 5. 实时性与反馈

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `age_ms` 持续变大 | RX 线程被阻塞/CPU 抢占 | 回调里不要做重活；提高 RX 线程优先级 |
| 1kHz 循环 `misses` 增长 | 控制线程负载高/日志太多 | 降低打印频率；用 `ControlLoop` 绝对时间调度；考虑 SCHED_FIFO |
| 反馈抖动大 | USB 聚合/主机调度 | dmcan 用 `low_latency=true`；减少同周期帧数 |

## 6. 安全

- 调试前把电机架空或断开负载。
- 首次运行用低 `--target`、低 `--kp/--kd`、短 `--duration`。
- Ctrl+C 后确认 `disable_all()` 已执行；必要时直接断电。

## 7. Windows（MSVC）

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `dmc.dll` 加载失败，WinError 126 | 缺 `dmcan.dll` / `libusb-1.0.dll` | 三个 DLL 放在同一目录；或把该目录加入 `PATH` |
| `dev_info.exe` 找不到设备 | WinUSB/libusb 驱动未装、设备被占用 | 安装/更新达妙模块驱动；关闭占用设备的程序 |
| 程序启动提示缺 VCRUNTIME140.dll | 目标机没有 MSVC 运行库 | 安装 VC++ 2015-2022 Redistributable |
| Python `import dmc` 报 DLL load failed | wheel 没装好或手动指定的 `dmc.dll` 缺依赖 | 用 Windows 专用 wheel；或设置 `DMC_LIBRARY_PATH` 并保证依赖同目录 |
| `--backend socketcan` 报 Unsupported | Windows 不支持 SocketCAN | Windows 只使用 `--backend dmcan` |

Windows 构建与打包见 [`docs/windows.md`](windows.md)。

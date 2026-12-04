# 架构说明

## 1. 分层

```
app        MotorSystem / ControlLoop
             │  Command / MotorState / Status
driver     DamiaoBus / DamiaoMotor / protocol
             │  CanFrame
transport  ICanTransport
             ├── SocketCanTransport
             └── DmcanTransport
```

| 层 | 负责 | 不负责 |
| --- | --- | --- |
| app | 组合设备/通道/电机、生命周期、命令分发、周期循环 | 协议细节、socket/USB |
| driver | 达妙帧编解码、电机状态、参数事务、使能/模式切换 | 控制算法、轨迹、线程调度 |
| transport | 打开/关闭设备、收发归一化 CAN 帧、总线错误上报 | 电机语义、0x7FF、位打包 |

## 2. 依赖规则

1. `transport/` 不 include `driver/`、`app/`。
2. `driver/` 只 include `transport/transport.hpp` 和 `can_frame.hpp`。
3. `app/` 只 include `driver/` 和 `transport/factory.hpp`。
4. 具体后端只在 `dmc_transport_factory` 中链接；`driver`/`app` 的编译单元不出现
   `socketcan_transport.cpp` / `dmcan_transport.cpp`。
5. 上层框架适配包只依赖 `dmc::app`，不直接依赖后端。

## 3. 线程模型

| 线程 | 归属 | 工作 |
| --- | --- | --- |
| RX 线程 | 每个 transport 一条（dmcan 由 SDK 通知线程） | 收帧、解码、更新电机状态、完成参数 promise |
| 控制线程 | 调用方/`ControlLoop` | `set_command`/`send`/`state`/参数事务 |
| 参数等待 | 控制线程阻塞等待 future | 超时/应答由 RX 线程完成 |

约定：

- RX 回调内只做 O(1) 查表和状态更新；不分配、不打印、不阻塞。
- `set_command`/`send` 由同一个控制线程调用。
- `state()` 内部加锁，可从任意线程调用。
- `read_param`/`write_param` 不能在 RX 回调里调用；驱动层用 thread-local 标记检测并返回
  `Reentrant`。

## 4. 生命周期

```
MotorSystem system(cfg);
system.initialize();   // 创建 transport -> 创建 bus -> bus.initialize() 注册 RX -> transport.open()
system.enable_all();   // 每台电机：写 CTRL_MODE -> 等应答 -> 回读 -> 5×0xFC
...                    // set_command()/send()/state()
system.disable_all();  // 5×0xFD
system.shutdown();     // 失能（若未失能）-> close(join RX) -> clear
```

`initialize()` 先注册所有 bus 的 RX handler，再 `transport.open()`，保证不会漏掉第一帧。

`shutdown()` 先 `transport.close()`（停止 RX 并 join），再销毁 bus，避免回调访问已释放对象。

## 5. 错误模型

所有可预期失败返回 `Status`：

```cpp
enum class ErrorCode {
  Ok, InvalidArgument, NotOpen, DeviceNotFound, Timeout, WouldBlock,
  BusOff, Io, Unsupported, Protocol, State, Reentrant, Internal
};
```

- 库内不 `exit()`、不抛异常。
- 传输层 `send()` 失败返回 `Status`；驱动层把首个错误向上返回。
- 参数事务超时返回 `Timeout`；迟到应答只更新缓存/丢弃，不完成已超时事务。
- 总线错误通过 `TransportError` 回调上报，`TransportStats::bus_errors` 计数。

## 6. 关键设计决策

| 决策 | 方案 | 理由 |
| --- | --- | --- |
| 传输粒度 | 1 transport = 1 设备/接口；`CanFrame.channel` 区分通道 | dmcan 双路共享设备；socketcan 天然单路 |
| RX 注册 | `open()` 前按通道注册，运行期不可变 | 热路径无锁 |
| 状态同步 | 每电机一把小锁 | 1kHz 下开销可忽略；避免无锁快照的 UB 风险 |
| 参数事务 | `(can_id, RID)` + promise + timeout | 替代全局 `read_write_save`，支持多电机 |
| 限幅 | per-motor，编码前 clamp | 防止定点回绕 |
| 发送 | 每周期全量发送 | 达妙电机需要持续帧 |
| 日志 | 可替换 handler | 上层可接管 |

## 7. 扩展点

### 新传输后端

实现 `dmc::transport::ICanTransport`，通过 `MotorSystem` 的工厂注入：

```cpp
class MyTransport final : public dmc::transport::ICanTransport {
    // open/close/send/add_rx_handler/...
};

auto transport = std::make_shared<MyTransport>(...);

dmc::app::MotorSystem system(std::move(config),
    [transport](const dmc::transport::TransportConfig&) {
        return dmc::Result<std::shared_ptr<dmc::transport::ICanTransport>>(transport);
    });
```

上层 `MotorSystem` 的使用方式不变。

### 新电机型号

在 `damiao_types.hpp` 的 `MotorType` 和 `kLimitTable` 中追加，保持下标一致。
如果有新的控制模式，需要同时扩展 `ControlMode`、`ModeCode` 和协议编解码。

### 上层框架适配

后续可在 `dmc::app` 之上加框架插件：

- `read()`：`state()` 快照；
- `write()`：`set_command()` + `send()`；
- 配置从框架参数/YAML 填充 `SystemConfig`；
- 不修改核心三层。

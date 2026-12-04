# 电机控制 SDK V1（冻结）

本目录是旧版电机控制资料的归档，**不再接受功能更新**，只保证可下载、可编译。

| 子目录 | 来源仓库 | 说明 |
| --- | --- | --- |
| [`电机SDK/`](电机SDK/) | kit-miao/motor-sdk | v1 电机 SDK：`libdm_device` 动态库 + `damiao_handle_*` / `device_*` 接口，含 C++ / Python / C# / Matlab 例程 |
| [`电机控制例程/`](电机控制例程/) | kit-miao/motor-control-routine | 平台例程：ROS1、ROS2、SocketCAN、STM32、Orin 载板 |

## 获取

两个目录都是子模块：

```bash
# 整个仓库带子模块
git clone --recursive <本仓库地址>

# 已经克隆过、只要 V1 这一层
git submodule update --init SDK/电机控制SDK/V1
```

## 与 V2 的关系

V2（`dm-motor-sdk`）是重新设计的分层 SDK，**与 V1 接口不兼容**：

- 电机层不再在库里（V1 的 `damiao_handle_*` 在 V2 中不存在），改为 `dmc::app::MotorSystem` / `dmc::driver::DamiaoBus` 等分层接口；
- 新增纯 C ABI（`libdmc`）与 Python 包，传输层可在 SocketCAN 与达妙 `libdmcan` 之间切换。

新项目请直接用 V2；存量项目迁移前先看 V2 目录的 README 与 `CHANGELOG.md`。

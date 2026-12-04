# 电机控制 SDK

按版本收纳电机控制相关的 SDK 与例程。

| 版本 | 内容 | 状态 |
| --- | --- | --- |
| [V1](V1/) | 旧版电机 SDK（`libdm_device` + `damiao_handle_*` / `device_*`）与电机控制例程（ROS1 / ROS2 / SocketCAN / STM32 / Orin） | 冻结，仅保留可下载 |
| [V2](V2/dm-motor-sdk/) | 新版分层电机 SDK（`dm-motor-sdk`：C++ / C ABI / Python，SocketCAN + dmcan 双后端） | **2.0.0，当前推荐** |

## 下载说明

`V1/` 下的两个目录是 **子模块**，需要连同子模块一起克隆：

```bash
git clone --recursive <本仓库地址>
```

网页上的「下载 ZIP」不含子模块内容；只用 V1 时可以只初始化这一段：

```bash
git submodule update --init SDK/电机控制SDK/V1
```

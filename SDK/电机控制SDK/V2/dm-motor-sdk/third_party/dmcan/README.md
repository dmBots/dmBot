# libdmcan 2.1.0

达妙 USB2CANFD 模块的 C ABI 库与头文件，来源为 DM Device SDK 2.1.0。

## 目录

- `include/dmcan/`：`dmcan.h`、`dmcan_types.h`、`dmcan_version.h`、`dmcan_export.h`
- `lib/linux/x86_64/libdmcan.so`
- `lib/linux/arm64/libdmcan.so`
- `lib/windows/msvc/dmcan.dll`、`dmcan.lib`、`libusb-1.0.dll`

Windows 目录只包含 MSVC x64 版本。

## 许可

`libdmcan` 与 `libusb-1.0.dll` 的再分发条款以达妙模块 SDK 和 libusb 的原始许可为准；
本项目代码的许可证不覆盖这些第三方二进制。详见仓库根目录 `THIRD_PARTY_NOTICES.md`。

## 升级

替换 `include/dmcan/` 与对应平台 `lib/` 下的文件，并确认
`dmcan_version.h` 中的版本与运行时库一致。当前版本为 2.1.0。

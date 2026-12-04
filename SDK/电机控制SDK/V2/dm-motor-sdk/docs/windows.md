# Windows 10/11 x64（MSVC）

本页是 Windows 10/11 x64（MSVC）构建说明。当前支持：

> 不需要源码的客户请使用 Windows 二进制包（文件名不带 `-src`），解压后运行 `bin\...exe`；
> 只有需要修改 SDK 或自行编译时才使用源码包。

- **Windows 10/11 x64**
- **MSVC（Visual Studio 2022）**
- **dmcan 后端**（USB2CANFD）
- C++ / C ABI / Python（ctypes）

暂不支持：

- Windows ARM64
- MinGW
- Windows 上的 SocketCAN

验证状态：Windows 10/11 x64 + MSVC 构建、DLL 加载、Python wheel 和 dmcan 真机测试已通过。

---

## 1. 环境要求

- Visual Studio 2022，安装 **Desktop development with C++**
- CMake ≥ 3.16
- Python 3.9+（只有 Python 绑定时需要）
- 达妙 USB2CANFD 模块，固件 V2.0.0 以上
- 目标机安装 **VC++ 2015-2022 Redistributable**
- Windows 端 libusb 兼容驱动（WinUSB）；设备未被识别时先安装/更新达妙模块驱动
- `dmcan.dll` 与 `libusb-1.0.dll` 必须和 `dmc.dll` 在同一目录

---

## 2. 构建

在 “Developer PowerShell for VS 2022” 中：

```powershell
cd path\to\dm-motor-sdk

cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 `
  -DDMC_WITH_SOCKETCAN=OFF `
  -DDMC_WITH_DMCAN=ON `
  -DDMC_BUILD_TESTS=ON

cmake --build build-win --config Release --parallel

Push-Location build-win
ctest -C Release --output-on-failure
Pop-Location
```

构建产生的关键文件：

```text
build-win\Release\dmc.dll
build-win\Release\dmc.lib
build-win\Release\dmc_*.lib
build-win\Release\velocity_tracking.exe
build-win\Release\dev_info.exe
build-win\Release\dmcan.dll
build-win\Release\libusb-1.0.dll
```

CMake 会通过 POST_BUILD 把 `dmcan.dll`、`libusb-1.0.dll` 复制到可执行文件目录。

---

## 3. 打包

生成 SDK 的 Windows ZIP 和 Windows 专用 wheel：

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package_windows.ps1
```

输出：

```text
release\dm-motor-sdk-<ver>-windows-x64-msvc.zip
release\stage\dm-motor-sdk-<ver>-windows-x64-msvc\
release\SHA256SUMS-windows.txt
```

包内：

```text
bin\
  velocity_tracking.exe
  mit_sine_tracking.exe
  dev_info.exe
  transport_check.exe
  dmc.dll
  dmcan.dll
  libusb-1.0.dll
lib\
  dmc.lib
  dmc_*.lib
  dmcan.lib
include\
  dmc\ dmc_c\ dmcan\
share\python\
  dmc_sdk-<ver>-py3-none-win_amd64.whl
README.txt
LICENSE
THIRD_PARTY_NOTICES.md
```

生成 public demo 包：

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package_examples_windows.ps1 `
  -SdkPrefix (Resolve-Path release\stage\dm-motor-sdk-*-windows-x64-msvc).Path
```

输出：

```text
release\dm-motor-public-<ver>-windows-x64-msvc.zip
release\dm-motor-public-<ver>-windows-x64-msvc-src.zip
```

---

## 4. Python wheel

Windows 包内的 wheel 是 **平台专用**：

```text
dmc_sdk-<ver>-py3-none-win_amd64.whl
```

它仍然是纯 Python ctypes，但 wheel 内包含：

```text
dmc\lib\dmc.dll
dmc\lib\dmcan.dll
dmc\lib\libusb-1.0.dll
```

安装：

```powershell
py -3 -m pip install share\python\dmc_sdk-<ver>-py3-none-win_amd64.whl
```

`dmc_def.py` 在 Windows 上会调用 `os.add_dll_directory()`，把 `dmc\lib` 加入 DLL 搜索路径。
如果手动指定库：

```powershell
set DMC_LIBRARY_PATH=C:\path\to\dmc.dll
set PATH=C:\path\to;%PATH%
```

`dmc.dll` 加载时会检查版本和 ABI，不配套会直接报错。

---

## 5. 快速检查

```powershell
.\bin\dev_info.exe --backend dmcan
.\bin\velocity_tracking.exe --check
.\bin\mit_sine_tracking.exe --check
```

`--check` 不打开设备、不使能电机。

零速使能：

```powershell
.\bin\velocity_tracking.exe `
  --backend dmcan --sn <SN> --channel 0 `
  --motor DM4310:0x01:0x11 `
  --mode vel --target 0 --duration 2
```

---

## 6. 已知限制

- 仅 MSVC x64；MSVC 与 MinGW 的静态库不可混用。
- 仅 dmcan 后端；SocketCAN 是 Linux 专用。
- `ControlLoop` 使用 `timeBeginPeriod(1)` 提升定时器精度，但不是硬实时。
- `ControlLoop::Config::priority` 在 Windows 上映射为 `THREAD_PRIORITY_TIME_CRITICAL`。
- `rx_priority` 在 Windows 上不生效，文档标注为忽略。
- Windows 基础构建、DLL 加载、Python wheel 和 dmcan 单电机控制已通过测试；长时间稳定性与多电机组合仍建议按现场配置验收。

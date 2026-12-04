# Python demo

前置：`dm-motor-sdk` 的 `libdmc.so`，以及 `dmc_sdk`（wheel 或源码里的 `dmc/` 包）。

## 一键运行（打包目录）

```bash
./run_python_demo.sh --check
./run_python_demo.sh --demo velocity --backend dmcan --sn <SN> \
    --motor DM4310:0x01:0x11 --target 0 --duration 2
./run_python_demo.sh --demo mit --backend dmcan --sn <SN> \
    --motor DM4310:0x01:0x11 --amplitude 0.3 --kp 10 --kd 0.5
```

`run_python_demo.sh` 在包根目录，会自动设置 `DMC_LIBRARY_PATH` 和 `PYTHONPATH`。

## 源码树里运行

```bash
export DMC_LIBRARY_PATH="$(cd ../.. && pwd)/build-release/libdmc.so"
export PYTHONPATH="$(cd ../.. && pwd)/python"
./run_demo.sh --check
./run_demo.sh --demo velocity --backend dmcan --sn <SN> --target 0 --duration 2
```

## Windows

Windows 包使用 MSVC 构建，Python demo 入口是包根目录的：

```bat
run_python_demo.bat --check
run_python_demo.bat --demo velocity --backend dmcan --sn <SN> --target 0 --duration 2
```

也可以直接运行：

```bat
python share\examples\python\run_demo.py --demo velocity --check
```

详见 [`docs/windows.md`](../../docs/windows.md)。

## 说明

- `--check` 只加载 `libdmc` 并打印版本，不打开设备、不使能电机。
- Python 侧是轮询 + `time.sleep`，不是硬实时；1 kHz 以上闭环请用 C++ `ControlLoop`。
- 默认 `--target 0`，首次调试请架空电机、从小目标开始。

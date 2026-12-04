# dm-motor-public

对外 C++ / Python demo 源码（目录 `examples/`）。**只依赖公开安装包 `dm-motor-sdk`，不包含内部源码。**

> 不需要改源码的客户，请直接使用 `dm-motor-public-<ver>-linux-<arch>.tar.gz`（二进制包），
> 解压后运行 `./bin/...`，不需要编译。

- C++ demo：`find_package(dmc)` + `dmc::app`
- Python demo：`dmc_sdk`（ctypes）+ `libdmc.so`
- 同一套后端：`dmcan`（USB 转 CANFD）和 `socketcan`（板载 CAN）
- Windows 支持 MSVC x64，见 [`docs/windows.md`](../docs/windows.md)
- 默认目标 0，先确认链路再给运动目标
- 包内附 `LICENSE` / `THIRD_PARTY_NOTICES.md`

## 目录

```
examples/
├── cpp/
│   ├── common/cli.hpp
│   ├── velocity_tracking.cpp
│   ├── mit_sine_tracking.cpp
│   └── CMakeLists.txt
├── python/
│   ├── demo_common.py
│   ├── velocity_tracking.py
│   ├── mit_sine_tracking.py
│   └── run_demo.sh
├── docs/QUICKSTART.md
├── README.md
└── CMakeLists.txt
```

## 前置

拿到 `dm-motor-sdk` 的公开包，并安装到某个前缀（或直接解压使用）：

```text
/opt/dmc/
├── include/dmc/ ...
├── include/dmc_c/dmc.h
├── lib/libdmc.so、libdmcan.so、libdmc_*.a
├── lib/cmake/dmc/
└── share/python/dmc_sdk-*.whl
```

## C++ demo

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=/opt/dmc
cmake --build build -j
```

先做装配检查（不打开硬件）：

```bash
./build/velocity_tracking --check
./build/mit_sine_tracking --check
```

dmcan 后端（USB 转 CANFD）：

```bash
./build/velocity_tracking \
  --backend dmcan --sn <SN> --channel 0 \
  --motor DM4310:0x01:0x11 \
  --mode vel --target 0 --rate 1000 --duration 2
```

SocketCAN 后端（板载 CAN）：

```bash
sudo ip link set can0 up type can bitrate 1000000 dbitrate 5000000 fd on

./build/velocity_tracking \
  --backend socketcan --interface can0 \
  --motor DM4310:0x01:0x11 \
  --mode vel --target 0 --rate 1000 --duration 2
```

MIT 正弦：

```bash
./build/mit_sine_tracking \
  --backend dmcan --sn <SN> \
  --motor DM4310:0x01:0x11 \
  --amplitude 0.3 --frequency 0.5 --kp 10 --kd 0.5 --duration 5
```

## Python demo

源码树里：

```bash
export DMC_LIBRARY_PATH=/opt/dmc/lib/libdmc.so
export PYTHONPATH=/opt/dmc/share/python        # 或 pip install 对应 wheel

./python/run_demo.sh --check
./python/run_demo.sh --demo velocity --backend dmcan --sn <SN> \
    --motor DM4310:0x01:0x11 --target 0 --duration 2
./python/run_demo.sh --demo mit --backend dmcan --sn <SN> \
    --motor DM4310:0x01:0x11 --amplitude 0.3 --kp 10 --kd 0.5
```

打包目录里用根目录的 `./run_python_demo.sh`，它会自动找同包的 `libdmc.so` 和
`share/python`，不需要手工设环境变量。

## 打包公开 demo 包

```bash
DMC_PREFIX=/opt/dmc ./scripts/package_examples.sh
```

输出在 `release/`：

- `dm-motor-public-<ver>-linux-<arch>.tar.gz`：SDK 包 + demo 二进制 + demo 源码 + wheel
- `dm-motor-public-<ver>-src.tar.gz`：demo 源码
- `SHA256SUMS`

打包后的目录里：

```
dm-motor-public-<ver>-linux-<arch>/
├── bin/                         # SDK 工具 + demo 可执行文件
├── include/ lib/                # dm-motor-sdk 公开头文件/库/CMake config
├── share/python/                # dmc_sdk wheel + dmc 包
├── share/examples/cpp/          # C++ demo 源码
├── share/examples/python/       # Python demo 源码
├── share/doc/dm-motor-public/   # 本 README + quickstart
├── run_python_demo.sh           # Python 一键运行
└── README.txt
```

## 安全

- 首次调试务必架空电机，先 `--target 0` 确认使能/失能、方向和反馈。
- MIT 模式从小幅度/低增益开始；`--amplitude`、`--kp`、`--kd` 不要一上来给大。
- 退出时 demo 会 `disable_all()`；异常/断电请直接断开电机电源。
- Python demo 是轮询循环，1 kHz 以上闭环请用 C++ `ControlLoop`。

## 文档

- [docs/QUICKSTART.md](docs/QUICKSTART.md)
- SDK 详细文档：`dm-motor-sdk` 交付包 `share/doc/dm-motor-sdk/`
  （quickstart / protocol / troubleshooting / python）

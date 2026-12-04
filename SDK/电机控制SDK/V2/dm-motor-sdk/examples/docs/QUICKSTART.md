# 公开 demo 快速上手

## 1. 检查 SDK 装配

C++：

```bash
./bin/velocity_tracking --check
```

Python：

```bash
./run_python_demo.sh --check
```

预期打印 `libdmc` 版本，不打开设备。

## 2. dmcan 后端（USB 转 CANFD）

```bash
# udev 权限（只需一次）
sudo cp share/dm-motor-sdk/udev/99-dmcan.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger

# 零速使能
./bin/velocity_tracking \
  --backend dmcan --sn <SN> --channel 0 \
  --motor DM4310:0x01:0x11 \
  --mode vel --target 0 --duration 2
```

Python：

```bash
./run_python_demo.sh --demo velocity \
  --backend dmcan --sn <SN> \
  --motor DM4310:0x01:0x11 --target 0 --duration 2
```

## 3. SocketCAN 后端（板载 CAN）

```bash
./share/dm-motor-sdk/scripts/setup_can.sh can0 1000000 5000000

./bin/velocity_tracking \
  --backend socketcan --interface can0 \
  --motor DM4310:0x01:0x11 \
  --mode vel --target 0 --duration 2
```

## 4. 小目标确认方向

```bash
./bin/velocity_tracking \
  --backend dmcan --sn <SN> \
  --motor DM4310:0x01:0x11 \
  --mode vel --target 0.2 --duration 3
```

## 5. MIT 正弦

```bash
./bin/mit_sine_tracking \
  --backend dmcan --sn <SN> \
  --motor DM4310:0x01:0x11 \
  --amplitude 0.3 --frequency 0.5 --kp 10 --kd 0.5 --duration 5
```

## 6. 排障入口

```bash
./bin/dev_info --backend dmcan
./bin/transport_check --backend dmcan --sn <SN> --channel-mask 0x1
```

更多说明见 `share/doc/dm-motor-sdk/troubleshooting.md`。

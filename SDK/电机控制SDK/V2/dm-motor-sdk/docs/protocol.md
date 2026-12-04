# 协议参考（达妙电机）

本文件是 `dm-motor-sdk` 驱动层实现的协议依据。所有多字节数值除 MIT 位打包外均为
**小端**；CAN ID 为 11 位标准帧。

## 1. 控制帧

| 功能 | 仲裁 ID | 长度 | 载荷 |
| --- | --- | --- | --- |
| MIT 控制 | `can_id + 0x000` | 8 | q(16) / dq(12) / kp(12) / kd(12) / tau(12) 位打包 |
| 位置速度 | `can_id + 0x100` | 8 | float position + float velocity |
| 速度 | `can_id + 0x200` | 4 | float velocity |
| 力位混控 | `can_id + 0x300` | 8 | float p_des + u16 v_des(×100) + u16 i_des(×10000) |

### 力位混控（`can_id + 0x300`）

**`v_des` 是限速、`i_des` 是电流限幅，都不是目标值。**

```
data[0..3] = p_des   位置给定，rad，float 小端
data[4..5] = v_des   限速，rad/s × 100，u16 小端，0~10000（对应 0~100 rad/s）
data[6..7] = i_des   电流限幅，标幺 × 10000，u16 小端，0~10000（对应 0~1.0）
```

- 电流标幺值 = 实际电流 ÷ 电机上电串口打印的 `Imax`；
- 超过上限按上限下发（固件侧也会截断），负数一律按 0 处理，编码时四舍五入到整数格点；
- 驱动层 `PosForceCommand { position, velocity_limit, current_limit }` 与之对应。

### MIT 位打包

```
data[0] = q >> 8
data[1] = q & 0xFF
data[2] = dq >> 4
data[3] = ((dq & 0x0F) << 4) | ((kp >> 8) & 0x0F)
data[4] = kp & 0xFF
data[5] = kd >> 4
data[6] = ((kd & 0x0F) << 4) | ((tau >> 8) & 0x0F)
data[7] = tau & 0xFF
```

定点换算：

```
q   = float_to_uint(position, -Q_MAX, +Q_MAX, 16)
dq  = float_to_uint(velocity, -DQ_MAX, +DQ_MAX, 12)
tau = float_to_uint(torque,   -TAU_MAX, +TAU_MAX, 12)
kp  = float_to_uint(kp, 0, 500, 12)
kd  = float_to_uint(kd, 0, 5,   12)
```

编码前由驱动层 clamp，避免超量程回绕成反号大指令。

## 2. 使能/失能/置零

| 功能 | 仲裁 ID | 长度 | 载荷 |
| --- | --- | --- | --- |
| 使能 | `can_id + mode` | 8 | 7 × `0xFF` + `0xFC` |
| 失能 | `can_id + mode` | 8 | 7 × `0xFF` + `0xFD` |
| 置零 | `can_id + mode` | 8 | 7 × `0xFF` + `0xFE` |

`mode` 是控制模式偏移：MIT `0x000`、位置速度 `0x100`、速度 `0x200`、位置力矩 `0x300`。
使能/失能必须发到电机当前实际所在模式的 ID 上，否则会静默失效。

驱动层的 `enable_all()` 顺序：

1. 写 `CTRL_MODE`（RID=10）；
2. 等待电机应答；
3. 回读 `CTRL_MODE` 并比对；
4. 连发 5 次 `0xFC`，间隔约 2 ms。

## 3. 反馈帧

反馈帧仲裁 ID = `master_id`（主站 ID），长度 8：

```
data[0] 高 4 位 = error
data[0] 低 4 位 = 电机 ID 低位
data[1..2] = q   (16 bit, 大端序拼装)
data[3..4] = dq  (12 bit)
data[4..5] = tau (12 bit)
```

解析：

```
q_uint   = (data[1] << 8) | data[2]
dq_uint  = (data[3] << 4) | (data[4] >> 4)
tau_uint = ((data[4] & 0x0F) << 8) | data[5]
```

反量化到 `[-Q_MAX, +Q_MAX]` / `[-DQ_MAX, +DQ_MAX]` / `[-TAU_MAX, +TAU_MAX]`。
`error != 0` 时应用层应结合基线判断是否为新故障，不要简单判非零。

## 4. 参数帧

| 功能 | 仲裁 ID | 长度 | 载荷 |
| --- | --- | --- | --- |
| 刷新状态 | `0x7FF` | 4 | `id_lo, id_hi, 0xCC, 0x00` |
| 读寄存器 | `0x7FF` | 8 | `id_lo, id_hi, 0x33, RID, 0,0,0,0` |
| 写寄存器 | `0x7FF` | 8 | `id_lo, id_hi, 0x55, RID, 4B LE` |
| 保存到 flash | `0x7FF` | 8 | `id_lo, id_hi, 0xAA, 0x01, 0,0,0,0` |

应答帧同样 8 字节：`id_lo, id_hi, cmd, RID, 4B 值`。

**识别规则（重要）**：参数应答按**载荷**识别（`payload[2] ∈ {0x33, 0x55, 0xAA}`），
不要依赖仲裁 ID；参数 ID 必须用完整 16 位：

```cpp
uint16_t id = payload[0] | (payload[1] << 8);
```

旧 SocketCAN 例程里的 `payload[0] & 0x0F` 只支持 0~15，本 SDK 不沿用。

### 寄存器类型

- `uint32`：RID `7..10`、`13..16`、`35..36`
- `float`：其余

读 float 寄存器时，把 4 字节按 IEEE-754 解释；驱动层 `ParamReply::is_float` 已给出类型。

### 控制模式码

写入 `CTRL_MODE`（RID=10）用 1~4：

| 模式 | 码 |
| --- | --- |
| MIT | 1 |
| 位置速度 | 2 |
| 速度 | 3 |
| 位置力矩 | 4 |

注意与帧 ID 偏移（`0x000/0x100/0x200/0x300`）不是同一套数值。

## 5. CAN / CAN FD

- `TransportConfig::fd = true`：使用 CAN FD，`brs` 可控；5 Mbps 数据段需要 120Ω 终端电阻。
- `fd = false`：经典 CAN，载荷 ≤ 8 字节。
- 传输层按自身配置决定线上帧类型；驱动层只填 `CanFrame` 的 ID/数据。

## 6. 安全建议

- 使能前确认电机转子处于安全状态；`set_zero` 会改变零点定义。
- 急停/失能路径应直接发 `0xFD`，不要依赖参数事务。
- 可选：写 `TIMEOUT`（RID=9）让电机在总线停更后自动失能；具体单位/下限按电机手册确认。
- MIT 模式 `kp/kd` 过大会导致剧烈运动；首次调试从低增益、小幅度开始。

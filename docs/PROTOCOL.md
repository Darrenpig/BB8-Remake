# BB8 控制协议

本文描述 `firmware/core/bb8_protocol.*` 实现的串口/蓝牙 ASCII 协议。默认用于 UART，也可直接承载在 BLE 透传、USB 虚拟串口或主机仿真上。

> 仓库里另有一条**二进制**链路：`ros2_ws/src/uart_cmd_vel` 直接订阅 `/cmd_vel`，下发 17 字节 `CMD_VEL` 帧（`AA 55 01 0C` + float32 `vx/vy/vomega` + XOR）。它面向另行实现该协议的下位机，与本文件的 `$CMD,...#` 协议**不互通**，二选一使用。规范见 [`UART_CMD_VEL.md`](UART_CMD_VEL.md)。

## 0. 传输与 RDK X5 桥接

| 链路 | 用途 | 备注 |
|---|---|---|
| UART 115200 8N1 | RDK X5 ↔ STM32 | 3.3 V TTL、共地；现场主链路 |
| USB CDC | 调试 / 无 UART 时 | 设备名 `COMx` 或 `/dev/ttyACM*` |
| TCP | 主机联调 | `bb8_server.exe --port 5555` 模拟 STM32 |
| HTTP/JSON | RDK 侧上层调用 | `tools/rdk_bridge.py`，底层仍转成同样的 ASCII 帧 |

RDK X5 侧推荐通过 `rdk_bridge.py` 使用协议，而不是在每个视觉/导航节点里手写串口：

| HTTP | 对应帧 | 说明 |
|---|---|---|
| `POST /cmd {"throttle":20,"turn":0}` | `$CMD,DRIVE,THR=20,TURN=0#` | 桥接会以 10 Hz 重发最后一次运动命令 |
| `POST /stop` | `$CMD,STOP#` | 停车并持续保活 |
| `POST /arm` | `$CMD,ARM#` | 成功 `$OK#`，失败 `$ERR,ARM#` |
| `POST /clear` | `$CMD,CLEAR#` | 清锁存故障 |
| `POST /mode {"mode":3}` | `$CMD,MODE,3#` | 运行时切模式 |
| `GET /status` | 解析 `$T,...#` | 返回最近遥测、故障名、收发计数 |

桥接的 10 Hz 保活是必要的：STM32 在 ARM 后 500 ms 收不到有效帧会触发 `COMM` 并停机。直接写串口的上层也必须自己维持心跳。

## 1. 帧格式

```text
$<body>[ *<CRC> ]#
```

- `$`：帧头，必须为 ASCII `0x24`。
- `<body>`：可打印 ASCII（`0x20..0x7E`），不含 `$` / `#` / `*`。
- `*<CRC>`：可选，两个大写或小写十六进制字符。
- `#`：帧尾，必须为 ASCII `0x23`。
- 单帧上限 95 字节（含 `$`、CRC 与 `#`）。

CRC 使用 CRC-8：

- 多项式 `0x07`
- 初值 `0x00`
- 不反转、不异或输出
- 计算范围：`$` 之后到 `*` 之前的所有字节（不含 `$` 和 `*`）

校验向量：`CRC8("123456789") = 0xF4`。

解析器行为：

- 收到新的 `$` 会丢弃未完成帧并重新开始；
- 帧内出现不可打印字符立即报错并复位；
- 超过 95 字节报 `BB8_ERR_OVERFLOW` 并复位；
- 同一时刻只缓存一帧；帧完成后必须由上层尽快取走。

## 2. 新命令帧

所有新命令都以 `CMD` 开头：

```text
$CMD,<VERB>[,<key=value> ... ]#
```

### 2.1 命令表

| 命令 | 语法 | 参数范围 | 说明 |
|---|---|---|---|
| 行驶 | `$CMD,DRIVE,THR=<n>,TURN=<n>#` | `-100..100` | `THR` 前后，`TURN` 左右；至少给一个 |
| 停车 | `$CMD,STOP#` | — | 油门/转向清零，但保持平衡与安全监控 |
| 模式 | `$CMD,MODE,<id>#` 或 `$CMD,MODE,MODE=<id>#` | `0..19` | 运行时切换模式 |
| 上使能 | `$CMD,ARM#` | — | 检查倾角/电压后允许运动；成功返回 `$OK#`，失败返回 `$ERR,ARM#` |
| 清故障 | `$CMD,CLEAR#` / `$CMD,CLEAR=TILT#` | `TILT/BATTERY/COMM/SENSOR/OVERSPEED` | 不带参数清除全部锁存故障 |
| 自动上报 | `$CMD,AUTO,<0\|1>#` | `0/1` | 打开/关闭周期遥测 |
| 查询 PID | `$CMD,GETPID#` | — | 返回 `$AP...TD...#` |
| 恢复 PID | `$CMD,RESETPID#` | — | 恢复默认增益，返回 `$OK#` |
| 设置 PID | `$CMD,SETPID,...#` | 见下表 | 六个参数必须同时给出 |
| 标定 | `$CMD,CAL,<deg>#` 或 `$CMD,CAL,ANG=<deg>#` | `-15..15` | 机械中值偏移，单位度 |

`SETPID` 参数（控制核心原生单位）：

| 键 | 范围 | 默认 | 含义 |
|---|---|---|---|
| `AP` | `0..10` | `1.294` | 角度环 Kp，m/s² per deg |
| `AD` | `0..5` | `0.246` | 角度环 Kd，m/s² per (deg/s) |
| `VP` | `0..20` | `2.96` | 速度环 Kp，deg per (m/s) |
| `VI` | `0..10` | `0.20` | 速度环 Ki，deg per (m/s·s) |
| `TP` | `0..1000` | `600` | 转向差速增益，PWM per 100% |
| `TD` | `0..1000` | `0` | 保留 |

### 2.2 示例

```text
$CMD,DRIVE,THR=40,TURN=-20*D3#
$CMD,STOP#
$CMD,MODE,3#
$CMD,ARM#
$CMD,CLEAR#
$CMD,AUTO,1#
$CMD,SETPID,AP=1.294,AD=0.246,VP=2.96,VI=0.2,TP=600,TD=0*40#
$CMD,GETPID#
$CMD,CAL,-0.4#
```

> `*D3` / `*40` 是示例 CRC。上位机可省略 CRC；带 CRC 时解析器会校验。

### 2.3 错误处理

解码失败时：

- 返回负错误码（`BB8_ERR_FORMAT / RANGE / CHECKSUM / OVERFLOW`）；
- 输出命令结构体被清零，不会部分生效；
- 应用层忽略该帧，不更新 `last_command_ms`；因此持续发送坏帧会触发通信超时。

## 3. 兼容旧协议

旧帧没有 `CMD` 前缀，字段以逗号分隔：

```text
$<dir>,<turn>,<pid_action>,<auto_action>,<ap_flag>,<vp_flag>,<tp_flag>[, ... ]#
```

前 7 个字段必须是单个数字：

| 字段 | 取值 | 含义 |
|---|---|---|
| `dir` | `0` 停 / `1` 前 / `2` 后 / `3` 左 / `4` 右 | 映射为 `THR = 0/60/-60/0/0`，`TURN = 0/0/0/-60/60` |
| `turn` | `0` 无 / `1` 左旋 / `2` 右旋 | 覆盖 `TURN = -60 / +60` |
| `pid_action` | `0` 无 / `1` 查询 / `2` 恢复默认 | 对应 `GETPID / RESETPID` |
| `auto_action` | `0` 无 / `1` 开 / `2` 关 | 对应 `AUTO` |
| `ap_flag` | `0/1` | 旧 PID 写入标志 |
| `vp_flag` | `0/1` | 旧 PID 写入标志 |
| `tp_flag` | `0/1` | 旧 PID 写入标志 |

示例：

```text
$1,2,0,0,0,0,0#      # 前进 + 右转
$0,0,1,0,0,0,0#      # 查询 PID
$0,0,0,1,0,0,0#      # 打开自动上报
$0,0,0,2,0,0,0#      # 关闭自动上报
```

旧协议中的 `AP/AD/VP/VI/TP/TD` 数值**不会生效**：

- 解析器会把 `legacy_pid_ignored` 置为 `true`；
- 上层可以记录日志；
- 这是有意的安全策略，避免旧 App 的无边界 PID 写入把车调飞；
- 请改用 `$CMD,SETPID,...`。

## 4. 遥测

### 4.1 旧格式

```text
$LV<left>,RV<right>,AC<acc>,GY<gyro>,CSB<distance>,VT<battery>#
```

| 字段 | 单位 | 说明 |
|---|---|---|
| `LV/RV` | m/s | 左右轮速 |
| `AC` | g | 加速度（当前核心填 0） |
| `GY` | deg/s | 俯仰角速度 |
| `CSB` | cm | 距离（由 mm / 10 得到） |
| `VT` | V | 电池电压 |

### 4.2 新格式

```text
$T,ANG=<pitch>,GY=<gyro>,SL=<left>,SR=<right>,BAT=<volt>,DST=<mm>,ACC=<g>,FAULT=<mask>,MODE=<id>,ARM=<0|1>[*CRC]#
```

| 字段 | 单位 | 说明 |
|---|---|---|
| `ANG` | deg | 俯仰角（已扣除机械中值） |
| `GY` | deg/s | 俯仰角速度 |
| `SL/SR` | m/s | 左右轮速 |
| `BAT` | V | 电池电压 |
| `DST` | mm | 测距 |
| `ACC` | g | 加速度（当前核心填 0） |
| `FAULT` | 位掩码 | `1=TILT, 2=BATTERY, 4=COMM, 8=SENSOR, 16=OVERSPEED` |
| `MODE` | `0..19` | 当前模式 |
| `ARM` | `0/1` | 是否已上使能 |

默认遥测周期 1000 ms；应用层可配置。演示程序使用 200 ms 以缩短仿真时间。

## 5. 模式编号

与上游 `Car_Mode` 一一对应：

| ID | 名称 | ID | 名称 |
|---|---|---|---|
| 0 | NORMAL | 10 | K210_SELF_LEARN |
| 1 | ULTRASONIC_FOLLOW | 11 | K210_MNIST |
| 2 | ULTRASONIC_AVOID | 12 | LIDAR_AVOID |
| 3 | WEIGHT | 13 | LIDAR_FOLLOW |
| 4 | PS2 | 14 | LIDAR_ALARM |
| 5 | LINE_TRACK | 15 | LIDAR_PATROL |
| 6 | DIFF_LINE_TRACK | 16 | LIDAR_LINE |
| 7 | K210_QR | 17 | LIDAR_WALL |
| 8 | K210_LINE | 18 | CCD_LINE |
| 9 | K210_FOLLOW | 19 | ELECTROMAGNETIC_LINE |

当前控制核心只实现 `NORMAL` 的平衡与差速行驶。其他模式可以被选择，但核心会把油门/转向清零并保持原地平衡；具体循迹、跟随、避障逻辑需要外部模式处理器接入。

## 6. 时序与安全

- 推荐控制周期：5 ms（200 Hz）。
- 通信超时：默认 500 ms，仅在 `ARM` 后生效。
- 任何有效命令都会刷新 `last_command_ms`，包括 `STOP`。
- 遥测发送不刷新命令时间戳，因此不能用自动上报“假装”保活。
- 安全故障与 `CLEAR/ARM` 的语义见 [`ARCHITECTURE.md`](ARCHITECTURE.md)。

## 7. 安全提示

- 协议没有身份认证；蓝牙/UART 链路必须限定在可信范围。
- CRC 只能发现传输错误，不能防止恶意构造。
- 首次上电请架空车轮，先验证方向、倾角符号和急停路径。
- 建议保留物理急停/断电开关，不要只依赖软件 `STOP`。
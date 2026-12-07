# 下位机通讯协议（cmd_vel 串口下发）

> 本文档描述 RDK X5 上 ROS 2 功能包 `uart_cmd_vel` 通过串口下发给**下位机（MCU）**的二进制协议。
> 功能包源码：`ros2_ws/src/uart_cmd_vel/`（节点 `cmd_vel_uart_node`）。

## 0. 与 `$CMD,...#` ASCII 协议的关系

本仓库有两条独立的串口链路，不要混用：

| 链路 | 编码 | 实现 | 用途 |
|---|---|---|---|
| `tools/rdk_bridge.py` | ASCII `$CMD,...#` / `$T,...#` | `firmware/core/bb8_protocol.*` | 本仓库 STM32F103RC 控制核心 |
| `ros2_ws/src/uart_cmd_vel` | 17 字节二进制 `CMD_VEL` | 下位机自实现（C 伪代码见 §5） | ROS 2 导航栈直接下发速度 |

`uart_cmd_vel` 面向实现本协议的下位机；仓库内的 `firmware/core` 目前仍只解析 ASCII 帧，不能直接读懂本文的二进制帧。

## 1. 物理层

| 项目 | 取值 |
|------|------|
| 接口 | UART（TTL 电平，交叉连接：RDK TX → MCU RX，RDK RX → MCU TX） |
| 波特率 | 115200（默认，节点参数 `baudrate` 可改） |
| 数据格式 | 8N1：8 数据位、无校验、1 停止位 |
| 流控 | 无 |
| 默认串口 | `/dev/ttyS1`（节点参数 `port` 可改） |

## 2. 帧格式（共 17 字节，大端帧头、小端数据）

```text
+------+------+----------+----------+---------------------------------------+----------+
| 偏移 | 字段 | 长度     | 取值     | 说明                                  |
+------+------+----------+----------+---------------------------------------+----------+
| 0    | HEAD | 2 字节   | AA 55    | 固定帧头                              |
| 2    | TYPE | 1 字节   | 0x01     | 帧类型：CMD_VEL（速度控制帧）         |
| 3    | LEN  | 1 字节   | 0x0C     | 数据区长度（12 字节）                 |
| 4    | DATA | 12 字节  | 见下     | float32 小端 ×3                       |
| 16   | CK   | 1 字节   | XOR      | 校验：字节 2..15 异或（共 14 字节）   |
+------+------+----------+----------+---------------------------------------+----------+
```

### DATA 数据区（12 字节，按 offset 4 起）

| 偏移(帧内) | 字段 | 类型 | 单位 | 正方向约定 |
|------------|------|------|------|------------|
| 4~7   | vx   | float32 小端 | m/s   | 前进为正 |
| 8~11  | vy   | float32 小端 | m/s   | 左移为正 |
| 12~15 | vomega | float32 小端 | rad/s | 逆时针（左转）为正 |

> 来源：ROS 标准 `geometry_msgs/msg/Twist`（话题 `/cmd_vel`）的 `linear.x / linear.y / angular.z`。

### 校验字节

```text
CK = TYPE ^ LEN ^ DATA[0] ^ ... ^ DATA[11]   （14 字节逐字节异或，帧头不参与）
```

## 3. 字节序与示例

- float32 均为 **IEEE 754 小端（little-endian）**。

**示例：vx=0.5 m/s，vy=0.0，vomega=1.0 rad/s**

```text
AA 55 01 0C 00 00 00 3F 00 00 00 00 00 00 80 3F 8D
└─┬─┘ │  │  └─────────┬─────────┘ └──────────┬──┘ └┬┘
 帧头 TYPE LEN   vx=0.5f              vomega=1.0f  CK
```

**示例：全部为 0（停车帧）**

```text
AA 55 01 0C 00 00 00 00 00 00 00 00 00 00 00 00 0D
```

## 4. 发送时机与频率

- ROS 侧每收到一帧 `/cmd_vel` 就发送一帧，限流参数 `min_interval` 默认 20ms（即最快 50Hz）。
- 话题无发布时**不发送**任何帧（没有心跳）。因此下位机必须自己做超时保护：

> **强烈建议：下位机若超过 300ms 未收到合法帧，自动停车（vx=vy=vomega=0）。**

## 5. 下位机解析建议（C 伪代码）

```c
// 状态机：找帧头 -> 收 TYPE/LEN -> 收 DATA -> 校验 -> 应用
uint8_t buf[17];
if (head_ok && type == 0x01 && len == 0x0C && xor_ok(buf[2..15]) == buf[16]) {
    float vx, vy, vw;
    memcpy(&vx,  &buf[4],  4);   // 小端 CPU（ARM/STM32）可直接 memcpy
    memcpy(&vy,  &buf[8],  4);
    memcpy(&vw,  &buf[12], 4);
    // vx/vy/vw 即目标速度，m/s 与 rad/s
} else {
    // 校验失败：整帧丢弃，重新同步帧头
}
```

解析要点：

1. 从字节流中扫描 `AA 55` 两个连续字节定位帧头，防粘包/错位。
2. 校验 `TYPE==0x01 && LEN==0x0C`，长度不符直接丢帧重新同步。
3. 校验失败（XOR 不匹配）整帧丢弃，**不要**只丢一个字节。
4. 解析成功后刷新“最后收到时间戳”，用于超时停车。

## 6. 协议可扩展性（预留）

帧类型字段 TYPE 目前只定义了 `0x01`（CMD_VEL）。将来可扩展：

| TYPE | 含义（预留，暂未使用） |
|------|------------------------|
| 0x01 | CMD_VEL 速度控制帧（本协议） |
| 0x02 | 预留：查询/心跳 |
| 0x03 | 预留：参数设置 |

上→下（MCU→RDK）回传协议本文档暂未定义；如需里程计回传，建议沿用同样的 `AA 55 + TYPE + LEN + DATA + XOR` 结构，另行扩展。

## 7. RDK 侧节点使用速查

```bash
# 编译（在仓库根目录）
cd ros2_ws && colcon build --packages-select uart_cmd_vel --symlink-install
source install/setup.bash

# 运行（默认 /dev/ttyS1 @115200，订阅 /cmd_vel）
ros2 run uart_cmd_vel cmd_vel_uart_node

# 自定义参数
ros2 run uart_cmd_vel cmd_vel_uart_node --ros-args \
  -p port:=/dev/ttyS3 -p baudrate:=115200 -p topic:=cmd_vel -p min_interval:=0.02

# 手动发一条速度测试
ros2 topic pub --once /cmd_vel geometry_msgs/msg/Twist \
  '{linear: {x: 0.5, y: 0.0, z: 0.0}, angular: {x: 0.0, y: 0.0, z: 1.0}}'
```

节点功能：订阅 `/cmd_vel`（Twist），每条消息限流后打包成上述 17 字节帧写入串口；串口打开失败会自动记录错误并在下一条消息到达时重试。

主机侧可用 `tests/test_uart_cmd_vel.py` 校验帧编码（不需要安装 ROS 2）：

```bash
python -m unittest tests.test_uart_cmd_vel
```

环回测试 `ros2_ws/src/uart_cmd_vel/test_loopback_pty.py` 需要 ROS 2 运行环境，在 RDK X5 上用 pty 虚拟串口验证整条链路。
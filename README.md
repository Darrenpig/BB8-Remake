# BB8-Remake · 本地增强版

上游仓库：[Darrenpig/BB8-Remake](https://github.com/Darrenpig/BB8-Remake)（AdventureX 2025 原型验证项目，MIT License）。

> **在线演示**：<https://darrenpig.github.io/BB8-Remake/> —— 浏览器里直接跑同一套 200 Hz 闭环：真实 CRC 帧、倾角/低压/通信故障注入、13 项验证场景一键复现。页面源码在 [`site/`](site/)。

本次工作不是简单改 README，而是在保留上游 `main.c` / Keil 工程原貌的前提下，为项目补上一层**可移植、可测试、可接入**的机器人控制核心：协议解析、安全监控、运行时模式切换、平衡控制、应用调度、闭环仿真、主机侧测试与可视化报告。

> 重要说明：上游仓库只提交了 `USER` 层（`main.c`、`myenum.h`、`AllHeader.h`、启动/中断模板和 Keil 工程），Keil 工程引用的 `../BSP`、`../APP`、`../CMSIS`、`../FWLib` 并不在仓库里。因此**原工程按现状无法编译**。本次新增的 `firmware/core` 不依赖那套缺失的 BSP，可以独立在主机上编译、运行和验证；目标板接入见 [`docs/BRINGUP.md`](docs/BRINGUP.md)。本仓库没有声称已完成 STM32 目标固件的编译或上板验证。

---

## 0. 实际系统架构：RDK X5 + STM32

项目现在按“两层控制”组织，而不是把视觉、语音、平衡全部塞进一颗 MCU：

<img src="docs/assets/rdk-x5-main-controller.png" width="430" alt="RDK X5 主控与打印骨架">

<img src="docs/assets/system-architecture.png" width="860" alt="BB8 × RDK × MCP 系统架构">

| 层级 | 硬件 | 职责 | 运行频率 |
|---|---|---|---|
| 感知与决策层 | **RDK X5**（Ubuntu + ROS 2） | 摄像头 / 激光雷达 / AI、任务规划、MCP 工具、HTTP/JSON 控制台、把高层意图翻译成速度/模式命令 | 10–30 Hz |
| 实时控制层 | **STM32F103RC** | 200 Hz 平衡闭环、IMU、编码器、安全监控、电机 PWM、协议解析与遥测 | 200 Hz |
| 执行层 | IBT_2 / L298N / 舵机 / 飞轮电机 | 主驱动、侧倾、飞轮、头部旋转与俯仰 | 由实时层直接驱动 |

- RDK X5 与 STM32 之间走 **UART 115200 8N1**（USB CDC 亦可），协议就是本仓库的 `$CMD,...#` / `$T,...#`。
- RDK 侧提供 `tools/rdk_bridge.py`：串口/TCP 接入、10 Hz 运动命令保活、HTTP JSON API 与网页控制台。
- 另有 ROS 2 功能包 `ros2_ws/src/uart_cmd_vel`：直接订阅 `/cmd_vel`，按 17 字节二进制 `CMD_VEL` 帧下发，面向实现该协议的下位机（规范见 [`docs/UART_CMD_VEL.md`](docs/UART_CMD_VEL.md)）。它与 `$CMD,...#` 链路不互通，二选一。
- 没有硬件时可用 `firmware/demo/bb8_server.c` 在电脑上模拟 STM32，RDK 桥接通过 TCP 连接它，端到端验证走同一套协议。
- 海报里的架构图把实时层标为 **Mega**；本仓库的实时层实现是 **STM32F103RC**。两者协议、控制职责和安全策略一致，换 MCU 不需要改上层接口。

> 配图说明：RDK X5 图为项目提供的渲染图（已裁掉“AI生成”水印），用于结构和接口说明；正式送印前建议替换为实拍照片。

---

## 1. 本次新增了什么

| 功能 | 位置 | 说明 |
|---|---|---|
| 协议解析器 | `firmware/core/bb8_protocol.*` | 增量状态机、长度/字符/范围校验、CRC-8、新旧协议兼容 |
| 新命令协议 | `docs/PROTOCOL.md` | `$CMD,...#`：行驶、停车、模式、ARM、清故障、PID、标定、自动上报 |
| 安全监控 | `firmware/core/bb8_safety.*` | 倾角、低电压、通信超时、传感器失效、超速；故障锁存/瞬态区分 |
| 运行时模式管理 | `firmware/core/bb8_mode.*` | 20 种模式，支持主机远程切换与按键轮换 |
| 平衡控制 | `firmware/core/bb8_balance.*` | 速度环 + 角度环串级控制、前馈、抗积分饱和、差速转向 |
| 应用调度层 | `firmware/core/bb8_app.*` | 串口字节输入 → 命令 → 安全 → 控制 → 电机/遥测的一站式接口 |
| RDK X5 桥接 | `tools/rdk_bridge.py` | 串口/TCP、10 Hz 命令保活、HTTP JSON API、网页控制台 |
| ROS 2 串口节点 | `ros2_ws/src/uart_cmd_vel/` | 订阅 `/cmd_vel`，17 字节二进制 `CMD_VEL` 帧，限流 50 Hz，串口失败自动重试 |
| 二进制协议规范 | `docs/UART_CMD_VEL.md` | `AA 55 + TYPE + LEN + float32 vx/vy/vomega + XOR`，含 MCU 解析伪代码 |
| 共享协议模块 | `tools/bb8_protocol.py` | Python 侧帧构造、CRC、流式拆帧与遥测解析，和 C 端同源 |
| TCP 仿真下位机 | `firmware/demo/bb8_server.c` | 无硬件时模拟 STM32：收协议、跑闭环、回遥测 |
| 被控对象仿真 | `firmware/sim/bb8_plant.*` | 倒立摆 + 电机一阶滞后 + 阻力 + 电量消耗 |
| 闭环演示 | `firmware/demo/bb8_demo.c` | 行驶、转向、扰动恢复、跌倒锁存、低电压锁存、通信超时与恢复 |
| C 单元/集成测试 | `tests/test_core.c` | 213 项检查，覆盖协议、CRC、PID、安全、模式、平衡、闭环 |
| Python 协议测试 | `tests/test_tools.py` | 8 项：CRC、拆帧、遥测解析、PID 范围 |
| ROS 2 帧编码测试 | `tests/test_uart_cmd_vel.py` | 4 项：协议向量、停车帧、帧布局、小端载荷 |
| 主机工具 | `tools/bb8ctl.py` | 构建、C/Python 测试、仿真、RDK 端到端、帧工具、HTML 报告 |
| 文档与配图 | `docs/`、`docs/assets/` | 协议、架构、目标板接入、RDK X5 与系统架构图 |

上游的 `BB8-Remake/main.c`、`AllHeader.h`、`myenum.h`、Keil 工程文件均未改动，方便对照原始工程。

---

## 2. 快速开始

### 环境

- Windows 10/11（主机验证）；RDK X5 侧为 Ubuntu + Python 3.10+
- Python 3.10+
- Visual Studio 2022 Build Tools，安装 “使用 C++ 的桌面开发” 工作负载（提供 `cl.exe` / `vcvars64.bat`）
- 主机工具无第三方依赖；RDK 串口模式需要 `pyserial`（`pip install pyserial`）

工具会自动通过 `vswhere.exe` 查找 MSVC；也可以设置环境变量 `VCVARS64` 指向 `vcvars64.bat`。

### 一键构建 + 测试 + 仿真 + RDK 端到端

```bash
cd BB8-Remake
python tools/bb8ctl.py all
```

产物：

- `build/bb8_tests.exe`：C 测试
- `build/bb8_demo.exe`：闭环演示
- `build/bb8_server.exe`：TCP 仿真下位机
- `build/demo.csv` / `demo.json`：逐 10 ms 的仿真数据与指标
- `build/report.html`：带 SVG 曲线的可视化报告

### 分步命令

```bash
python tools/bb8ctl.py build          # 只编译三个可执行文件
python tools/bb8ctl.py test           # 213 项 C 检查 + 12 项 Python 测试
python tools/bb8ctl.py demo           # 跑闭环场景并生成报告
python tools/bb8ctl.py e2e            # RDK 桥接 ↔ TCP 仿真下位机端到端
python tools/bb8ctl.py frame drive --throttle 40 --turn -20
python tools/bb8ctl.py parse "$CMD,MODE,3#"
```

`frame` 默认带 CRC，并自动调用 C 解码器回读校验；`--no-crc` 可关闭。

### RDK X5 侧运行桥接

```bash
# 真实串口（RDK X5 40-pin UART 或 USB-TTL）
python3 tools/rdk_bridge.py --transport serial --serial-port /dev/ttyS3 --baud 115200

# 无硬件：先启动仿真下位机，再用 TCP 连接
python tools/bb8ctl.py e2e
```

默认 HTTP 控制台为 `http://127.0.0.1:8080/`，提供 `/status`、`/cmd`、`/arm`、`/stop`、`/clear`、`/mode`、`/setpid`、`/raw`。桥接会以 10 Hz 重发最后一次运动命令，避免 STM32 的 500 ms 通信超时。

### ROS 2 直接下发（uart_cmd_vel）

适用于实现了 17 字节二进制 `CMD_VEL` 协议的下位机：

```bash
cd ros2_ws
colcon build --packages-select uart_cmd_vel --symlink-install
source install/setup.bash
ros2 run uart_cmd_vel cmd_vel_uart_node --ros-args -p port:=/dev/ttyS3
```

主机侧不装 ROS 2 也能校验帧编码：

```bash
python -m unittest tests.test_uart_cmd_vel
```

协议细节、字节序和 MCU 解析伪代码见 [`docs/UART_CMD_VEL.md`](docs/UART_CMD_VEL.md)。

---

## 3. 验证结果

当前机器上的实际运行结果：

```text
checks: 213, failures: 0
c test: PASS
python protocol test: PASS

BB8 host scenario
  average speed (4-5 s): 0.393 m/s
  max pitch (normal):    5.214 deg
  pitch after kick:      0.132 deg
  final position:        0.104 m
  telemetry frames:      60
  tilt fault at:         8000 ms
  battery fault at:      9000 ms
  comm fault at:         10405 ms
  [PASS] telemetry_stream_alive
  [PASS] drive_tracks_speed
  [PASS] upright_during_drive
  [PASS] disturbance_recovered
  [PASS] tilt_fault_latched
  [PASS] tilt_stops_motors
  [PASS] battery_fault_latched
  [PASS] battery_stops_motors
  [PASS] comm_stops_motors
  [PASS] rearm_motion_restored
  [PASS] comm_fault_detected
  [PASS] comm_fault_cleared
  [PASS] no_nan_values
demo: PASS
e2e: PASS (connected=True, armed=True, speed=0.400 m/s, frames_rx≈25, frames_tx≈24)
all: PASS
```

报告示例：`build/report.html`（俯仰角、速度、PWM、电压曲线 + 检查项/指标表）。

RDK 端到端验证的实际链路是：

```text
HTTP /arm, /cmd
      │
      ▼
tools/rdk_bridge.py ──TCP──► build/bb8_server.exe
      │                         │
      └──── $T 遥测 ◄───────────┘
```

2.2 秒后轮速达到 `0.400 m/s`，说明 RDK 侧命令、10 Hz 保活、STM32 协议解析、平衡控制和遥测回传整条链路是通的。

这些结果验证的是**控制核心与 RDK 桥接在主机/TCP 仿真中的行为**，不等于实车参数已经调好；实车仍需按 [`docs/BRINGUP.md`](docs/BRINGUP.md) 做传感器标定、电机方向和 PID 整定。

---

## 4. 目录结构

```text
BB8-Remake/
├─ firmware/
│  ├─ core/                 # 可移植控制核心（不依赖 STM32 外设库）
│  │  ├─ bb8_types.h
│  │  ├─ bb8_protocol.*     # 帧解析 / 命令解码 / 遥测编码
│  │  ├─ bb8_safety.*       # 安全监控与故障锁存
│  │  ├─ bb8_mode.*         # 模式管理
│  │  ├─ bb8_pid.*          # 带抗饱和的 PID
│  │  ├─ bb8_balance.*      # 串级平衡控制
│  │  └─ bb8_app.*          # 应用调度层（推荐接入点）
│  ├─ sim/bb8_plant.*       # 主机仿真被控对象
│  └─ demo/
│     ├─ bb8_demo.c         # 闭环演示与帧解码 CLI
│     └─ bb8_server.c       # TCP 仿真下位机（RDK 联调用）
├─ tests/
│  ├─ test_core.c           # 213 项 C 检查
│  ├─ test_tools.py         # 8 项 Python 协议测试
│  └─ test_uart_cmd_vel.py  # 4 项二进制帧编码测试
├─ tools/
│  ├─ bb8ctl.py             # 构建/测试/仿真/报告/帧工具
│  ├─ bb8_protocol.py       # Python 协议构造/解析（共享）
│  └─ rdk_bridge.py         # RDK X5 串口/TCP ↔ HTTP 桥接
├─ ros2_ws/
│  └─ src/uart_cmd_vel/     # ROS 2 节点：/cmd_vel → 17 字节二进制帧
│     ├─ uart_cmd_vel/frame.py              # 帧编码（纯 Python，可单测）
│     └─ uart_cmd_vel/cmd_vel_uart_node.py  # 订阅、限流、串口写入
├─ docs/
│  ├─ assets/               # RDK X5 与系统架构配图
│  ├─ PROTOCOL.md           # 协议规范
│  ├─ UART_CMD_VEL.md       # 二进制 CMD_VEL 下位机协议
│  ├─ ARCHITECTURE.md       # 架构、控制律、单位与符号
│  └─ BRINGUP.md            # STM32 / RDK X5 接入与整定
├─ BB8-Remake/              # 上游 USER 层与 Keil 工程（未改动）
├─ README.md
├─ CHANGELOG.md
└─ LICENSE.txt
```

---

## 5. 控制核心怎么工作

顶层链路：

```text
RDK X5                        STM32F103RC
┌────────────────────┐       ┌────────────────────────────┐
│ ROS 2 / 视觉 / AI   │       │ 协议解析 → 安全 → 平衡控制 │
│ 任务规划 / MCP      │       │ 200 Hz 闭环 / 电机 PWM     │
│ rdk_bridge.py       │ UART  │ bb8_app                     │
│ HTTP/JSON 控制台    │◄─────►│ 遥测 / 故障 / 模式          │
└────────────────────┘ 115200└────────────────────────────┘
```

- RDK 负责“去哪里、看什么、说什么”，以 10–30 Hz 下发速度/模式；
- STM32 负责“站不站得住”，以 200 Hz 做平衡、限幅、急停；
- 桥接以 10 Hz 重发最后一次运动命令，500 ms 没有有效帧就触发 `COMM` 停机；
- 没有 RDK 时，任何串口终端/旧 App 仍可直接说同一套协议。

STM32 内部数据流：

```text
UART/BLE bytes
      │
      ▼
 bb8_parser ──► bb8_protocol_decode ──► bb8_command
                                          │
                                          ▼
                                     bb8_app
                       ┌─────────────────┼─────────────────┐
                       ▼                 ▼                 ▼
                  bb8_mode          bb8_safety        bb8_balance
                       │                 │                 │
                       └────────────► 电机 PWM ◄───────────┘
                                          │
                                          ▼
                                     bb8_telemetry
```

推荐控制周期 **200 Hz（5 ms）**。`bb8_app_step()` 每次调用完成：

1. 读取传感器快照（俯仰角、角速度、左右轮速、电压、传感器有效标志）；
2. 处理待执行的 ARM 请求；
3. 更新安全监控（故障锁存/瞬态）；
4. 仅在允许运动时运行平衡控制，否则电机归零并清空积分；
5. 按周期生成遥测帧（可关闭 CRC / 切换旧格式）。

控制律采用“速度环 → 角度参考 + 角度环”的串级结构，并加入速度前馈和重力前馈：

```text
target_speed = throttle/100 * max_speed
a_ff          = drag * target_speed
theta_ff      = atan(a_ff / g)
theta_ref     = theta_ff + speed_pid(target_speed - speed)
accel         = a_ff + angle_pid(pitch - theta_ref, gyro)
pwm           = accel / max_accel * max_pwm
left          = pwm + turn_diff
right         = pwm - turn_diff
```

单位与符号约定见 [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)。默认参数是在仿真模型上整定的起点，不是实车最终参数。

---

## 6. 安全策略

| 故障 | 触发条件（默认） | 行为 |
|---|---|---|
| `TILT` | 俯仰角绝对值 > 35° | 锁存，电机归零，必须 `CLEAR + ARM` |
| `BATTERY` | 电压 < 10.5 V | 锁存，电机归零，必须 `CLEAR + ARM` |
| `COMM` | 已 ARM 且 > 500 ms 未收到有效帧 | 瞬态，恢复通信后自动解除 |
| `SENSOR` | 传感器有效标志为 false | 瞬态，恢复后自动解除 |
| `OVERSPEED` | 轮速绝对值 > 2.0 m/s | 瞬态，恢复后自动解除 |

锁存故障在条件仍存在时，即使发送 `CLEAR` 也会在下一个控制周期重新锁存。`ARM` 前会再次检查倾角与电压。

新增的 `$CMD,CLEAR#` 和 `$CMD,ARM#` 让故障复位/上使能可以远程完成；原固件只能靠复位或按键。

---

## 7. 协议

完整规范见 [`docs/PROTOCOL.md`](docs/PROTOCOL.md)。几个例子：

```text
$CMD,DRIVE,THR=40,TURN=-20*D3#      # 前进 40%，左转 20%
$CMD,STOP#                          # 停车
$CMD,MODE,3#                        # 切换到负重模式
$CMD,ARM#                           # 安全上使能
$CMD,CLEAR#                         # 清除锁存故障
$CMD,AUTO,1#                        # 打开周期遥测
$CMD,SETPID,AP=1.294,AD=0.246,VP=2.96,VI=0.2,TP=600,TD=0#
$CMD,GETPID#
```

兼容 Yahboom App 的旧帧：

```text
$1,2,0,0,0,0,0#                     # 前进 + 右转
$0,0,1,0,0,0,0#                     # 查询 PID
$0,0,0,1,0,0,0#                     # 打开自动上报
```

旧协议中的 PID 写入字段（`AP/AD/VP/VI/TP/TD`）会被**有意忽略**并置位 `legacy_pid_ignored`：原实现按固定下标和 `atof` 直接改增益，缺少范围校验，容易把车调飞。请改用 `$CMD,SETPID,...`，六个参数必须同时给出。

---

## 8. 目标板接入

摘要：

1. 把 `firmware/core/*.c` 加入 Keil 工程（原工程使用 StdPeriph，C99 即可）；
2. 在 200 Hz 定时任务里组装 `bb8_sensors_t`（角度用度、角速度用度/秒、轮速用米/秒）；
3. 串口/BLE 收到的每个字节调用 `bb8_app_rx_byte()`；
4. 调用 `bb8_app_step()`，把返回的 `motors.left/right` 映射到实际 PWM（`-1000..1000`）；
5. 若 `tx_ready`，把 `tx` 原样发出；
6. 先低速、架空测试电机方向与倾角符号，再做 PID 整定。

完整步骤、单位约定、整定顺序和验收清单见 [`docs/BRINGUP.md`](docs/BRINGUP.md)。

---

## 9. 上游仓库现状与已知限制

- 上游仓库的 Keil 工程引用 `../CMSIS`、`../FWLib`、`../BSP`、`../APP`，这些目录未提交；
- 上游 `main.c` 依赖 `intsever.h`、`app_mode.h`、`bsp.h` 等大量缺失头文件；
- 本次没有补写或伪造那套厂商 BSP，也没有改动上游代码；
- 目标板编译/烧录/实车测试未执行，因为本机没有 Keil、对应开发板和传感器；
- RDK 桥接的 **TCP 仿真链路**已通过端到端验证；真实 RDK X5 + STM32 串口链路尚未上板验证；
- `uart_cmd_vel` 的二进制链路未在真机上验证；仓库内 `firmware/core` 只解析 `$CMD,...#` ASCII 帧，不能直接消费该二进制帧；
- 仿真被控对象是简化的倒立摆模型，用于验证控制/安全逻辑，不是数字孪生；
- 旧协议 PID 写入被禁用；
- 海报架构图的实时层写的是 Mega；本仓库代码目标是 STM32F103RC，二者接口/协议一致，但未在同一台实车上同时验证；
- 主机工具目前面向 Windows + MSVC；控制核心本身是标准 C11，可移植到 ARMCC/GCC，但跨平台构建脚本尚未提供；
- RDK X5 渲染图已裁掉水印，正式对外发布前建议替换为实拍。

---

## 10. License

上游代码与新增代码均按仓库根目录的 MIT License 分发。上游作者与 Yahboom 相关代码的版权归各自作者所有。

---

## English summary

This fork keeps the original BB8-Remake USER-layer snapshot untouched and adds a portable, host-verifiable control core:

- robust frame parser with CRC-8 and legacy Yahboom compatibility;
- safety supervisor (tilt, battery, command timeout, sensor fault, overspeed);
- runtime mode manager, anti-windup PID, cascaded balance controller;
- application layer that turns bytes into motor commands and telemetry;
- inverted-pendulum plant, closed-loop demo, 213 C checks, 12 Python tests;
- RDK X5 bridge (`tools/rdk_bridge.py`) with serial/TCP transport, 10 Hz heartbeat, HTTP JSON API and web console;
- a ROS 2 package (`ros2_ws/src/uart_cmd_vel`) that streams 17-byte binary CMD_VEL frames from `/cmd_vel`, with host-side frame tests;
- a TCP STM32 simulator (`bb8_server.exe`) and an end-to-end RDK -> protocol -> balance -> telemetry test.

Run `python tools/bb8ctl.py all`. The target STM32 build is **not** verified because the upstream BSP/APP/CMSIS/FWLib layers are absent; hardware integration is documented in [`docs/BRINGUP.md`](docs/BRINGUP.md).
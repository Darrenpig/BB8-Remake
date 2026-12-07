# ReMake-BB8 · DDC 2026 地瓜机器人黑客松

<p align="center">
  <img src="docs/assets/cover.png" alt="ReMake BB-8 · 把电影里的机器人造进现实" width="100%">
</p>

<p align="center">
  <img alt="license" src="https://img.shields.io/badge/license-MIT-2ea44f">
  <img alt="control loop" src="https://img.shields.io/badge/control-200%20Hz-e8592a">
  <img alt="decision layer" src="https://img.shields.io/badge/RDK-X5-1f6feb">
  <img alt="real-time layer" src="https://img.shields.io/badge/MCU-STM32F103RC-03234b">
  <img alt="C checks" src="https://img.shields.io/badge/C%20checks-213%20passing-2ea44f">
  <img alt="closed-loop scenarios" src="https://img.shields.io/badge/scenarios-13%2F13-2ea44f">
  <img alt="python" src="https://img.shields.io/badge/python-3.10%2B-3776ab">
</p>

> 48 小时，把电影里的 BB-8 拆开、重做：全 3D 打印球体 + 五轴执行 + RDK X5 决策层 + STM32 实时闭环。
>
> 赛道：创意交互　｜　队伍：ReMake-BB8（DarrenPig · 结构/电控；孙正旭 · 软件/MCP）　｜　现场：2026-12-05 12:00 — 12-07

| 交付物 | 地址 / 说明 |
|---|---|
| 源码仓库 | <https://github.com/Darrenpig/BB8-Remake> |
| 在线闭环演示 | <https://darrenpig.github.io/BB8-Remake/>（浏览器里跑同一套 200 Hz 闭环、协议与故障注入） |
| 3 分钟演示视频 | 发布渠道：小红书；话题 `#DDC2026` `#地瓜机器人`；3:00 / 1920×1080 / 30 fps，链接与源文件随工作台提交 |
| 工程手册与资料包 | 工作台提交（工程手册 PDF、易拉宝、路演 Deck、装配与 BOM 资料） |

**3 分钟视频结构**（3:00 / 1920×1080 / 30 fps）：0:00 开场 · 0:18 命题（球在滚，头不能掉）· 0:33 结构（全 3D 打印，五轴）· 1:06 运动（5 ms 闭环）· 1:24 闭环仿真（13 场景）· 1:38 固件（213 条断言）· 1:53 安全（故障锁存）· 2:04 智能（RDK X5 × MCP）· 2:20 复现（打印件 / BOM）· 2:45 数据 · 2:54 收尾。视频为技术拆解与仿真画面，实机画面待上板后补拍。

一句话：这是一个“上层可以很聪明，下层必须很可靠”的球形机器人平台。RDK X5 负责看、听、规划，STM32 以 200 Hz 负责站住和急停；两者之间只有一条带 CRC 的串口协议。协议、控制、安全逻辑都能在普通电脑上复现和验证，不需要先有一台装好的车。

**评委速览**

| 评审项 | 章节 |
|---|---|
| 应用场景 | [§1](#1-应用场景) |
| 方案架构 | [§2](#2-方案架构) |
| 成员贡献 | [§3-成员贡献](#3-成员贡献) |
| 已有基础 | [§4-已有基础（赛前）](#4-已有基础赛前) |
| 现场新增 | [§5-现场新增（48 小时）](#5-现场新增48-小时) |
| 测试结果 | [§6-测试结果](#6-测试结果) |
| 版本 / 依赖 / 硬件连接 / 运行方法 | [§7-复现说明](#7-复现说明版本依赖硬件连接运行方法) |

---

## 1. 应用场景

BB-8 的价值不只是“像电影”，而是它把一个高难度控制问题做成了可以拆开教学的平台：球壳在滚、车体在晃、头不能掉，任何一层没做好都会立刻表现出来。

| 场景 | 真实需求 | 本项目提供什么 | 当前状态 |
|---|---|---|---|
| **创客 / STEAM 教学、高校机器人课程** | 一套能同时讲机械、电子、控制、上位机的教具，学生能拆、能改、能验收 | 45 类 / 54 件打印件 + 74 项物料 + 5 份装配文档；控制核心与 213 条断言可单独做实验；协议与安全策略有完整规范 | 文档与主机侧完整；整机装配需按资料包执行 |
| **科技馆 / 发布会 / 校园开放日互动** | 近距离、低门槛的机器人互动，出故障能立刻停 | 球形外观 + 磁吸悬浮头 + MCP 工具化交互入口（设计）；倾角、低压、通信超时、超速四类故障锁存或瞬态停机 | 交互链路已设计，实车整定未完成 |
| **移动机器人 / 具身智能的算法验证底座** | 上层模型频繁更换，但不能让模型直接碰电机 | RDK X5（10–30 Hz 决策）+ STM32（200 Hz 闭环）两层解耦；上层只能下发受约束的速度、模式、ARM 指令 | 仿真与 TCP 链路已验证；真实串口链路待上板 |
| **开源硬件复刻与二次开发** | 拿到包就能开工，而不是只有一段演示视频 | MIT 许可；BOM、装配工序、验收标准、协议、测试全部公开；机械模型与 CNC 发件包在 `hardware/` | 装配文档、关键模型、CNC 发件包已入库；完整 STL 集合随资料包交付 |

> 边界说明：当前交付是**可复现的工程底座 + 仿真验证**，不是量产产品。第 2、3 类场景需要先完成实车装配、传感器标定与 PID 整定，步骤见 [`docs/BRINGUP.md`](docs/BRINGUP.md)。

---

## 2. 方案架构

项目按“两层控制”组织，而不是把视觉、语音、平衡全部塞进一颗 MCU。

<img src="docs/assets/rdk-x5-main-controller.png" width="430" alt="RDK X5 主控与打印骨架">

<img src="docs/assets/system-architecture.png" width="860" alt="BB8 × RDK × MCP 系统架构">

| 层级 | 硬件 | 职责 | 运行频率 |
|---|---|---|---|
| 感知与决策层 | **RDK X5**（Ubuntu + ROS 2） | 摄像头 / 语音 / AI、任务规划、MCP 工具接口（设计）、HTTP/JSON 控制台、把高层意图翻译成速度/模式命令 | 10–30 Hz |
| 实时控制层 | **STM32F103RC** | 200 Hz 平衡闭环、IMU、编码器、安全监控、电机 PWM、协议解析与遥测 | 200 Hz |
| 执行层 | IBT_2 / L298N / 舵机 / 飞轮电机（按 MK3 基线） | 主驱动、侧倾、飞轮、头部旋转与俯仰 | 由实时层直接驱动 |

**机械与执行机构**沿用 Joe's Drive MK3 开源方案（本仓库不重复分发 STL）：

| 通道 | 执行器 | 作用 |
|---|---|---|
| 主驱动 | 2× 165 rpm 直流减速电机（并联） | 摩擦带动球壳前进 / 转向 |
| 侧倾 S2S | 1× 84 rpm | 推动飞轮组件左右倾 |
| 飞轮 | 1× 612 rpm + 约 8 kg 钢丸配重 | 陀螺稳定，球体“站住不倒” |
| 头顶旋转 | 1× 100 rpm | 头部 360° 旋转 |
| 头顶俯仰 | 2× 舵机 + 120 mm 拉杆 | 点头 / 俯仰 |

供电为 12 V 6S2P 镍氢电池组，3× IBT_2 + 1× L298N 分五路驱动；舵机单独 7.2 V 大电流降压，逻辑与动力分开走，单点共地。引脚、上电顺序和故障对照见 [`hardware/assembly/04_固件烧录与接线.md`](hardware/assembly/04_固件烧录与接线.md)。

### 2.1 软件链路

```text
RDK X5                        STM32F103RC
┌────────────────────┐       ┌────────────────────────────┐
│ ROS 2 / 视觉 / AI   │       │ 协议解析 → 安全 → 平衡控制 │
│ 任务规划 / MCP      │       │ 200 Hz 闭环 / 电机 PWM     │
│ rdk_bridge.py       │ UART  │ bb8_app                     │
│ HTTP/JSON 控制台    │◄─────►│ 遥测 / 故障 / 模式          │
└────────────────────┘ 115200└────────────────────────────┘
```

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

### 2.2 四条设计原则

1. **决策与闭环分离**：上层 10–30 Hz 只回答“去哪里、看什么、说什么”；下层 200 Hz 只回答“站不站得住”。上层卡顿不会让车立刻倒。
2. **协议是唯一边界**：`$CMD,...#` / `$T,...#` 同时被 C 控制核心、Python 桥接、TCP 仿真下位机使用；换 MCU 或换上位机不改协议。
3. **故障必须可锁存、可复现**：倾角、低压、通信超时、传感器失效、超速都在主机测试里注入过，不靠“现场应该没事”。
4. **先仿真后上车**：倒立摆被控对象 + 电机一阶滞后 + 阻力 + 电量消耗，先在电脑上把闭环和安全跑通，再谈实车整定。

> 配图说明：RDK X5 图为项目提供的渲染图（已裁掉“AI生成”水印），用于结构和接口说明。
> 海报与 3 分钟视频沿用 MK3 原方案的 **Mega 2560** 表述；本仓库的实时层实现是 **STM32F103RC**。两者协议、控制职责和安全策略一致，换 MCU 不需要改上层接口。

---

## 3. 成员贡献

队伍 2/4 人（赛事允许 4 人），仍在补人。

| 成员 | 主责 | 在本仓库 / 资料中的可见产出 |
|---|---|---|
| **DarrenPig** | 结构 / 电控：MK3 版本判定与装配工艺、打印与采购清单、CNC 发件、接线与上电、整机装配 | `hardware/assembly/`、`hardware/models/`、`hardware/cnc/`；打印件试装与工序核对、接线与上电检查、整机装配 |
| **孙正旭** | 软件 / MCP：固件与协议、RDK 桥接、ROS 2、仿真与测试、文档与在线演示、MCP 工具接口（设计） | `firmware/core/`、`tools/`、`ros2_ws/`、`tests/`、`docs/`、`site/` |
| **共同** | 选题、架构取舍、现场演示与答辩 | 路演 Deck、易拉宝、3 分钟演示视频 |

AI 协作不是“代写”，而是把工程流程跑得更快：赛事环境接入、官方资料解析、装配文档生成、测试补齐、展示物料制作都有逐条记录。截至 12-06 12:15 的快照：6 个会话、260 次模型请求、267 次工具调用、3636 万 tokens（其中 96.6% 是缓存读）；完整时间线见工作台提交的《AI 开发记录》PDF。

AI 生成的代码不直接获得信任：新增控制核心由 213 条断言、13 个闭环场景和人工复核共同把关；感知与决策可以交给模型，电机指令仍然只能走受约束的协议。代码与文档的最终取舍、验收和现场演示由两名成员负责。

---

## 4. 已有基础（赛前）

“已有基础”指开赛前就存在、本次直接复用或对照的资产，不等于本次新增。本仓库就是这一版 2025 原型的延续，不是另起一个仓库。

| 资产 | 时间 / 来源 | 提供了什么 | 本次如何处理 |
|---|---|---|---|
| **赛前版本（同一仓库，2025 原型）** | 2025-07 — 2025-10，DarrenPig | STM32F103RC Keil 工程的 `USER` 层：`main.c`、`AllHeader.h`、`myenum.h`、启动/中断模板、20 种 `Car_Mode`、Yahboom App 旧协议 | 原样保留在 `BB8-Remake/`，不改动；作为协议语义与模式编号的对照基线 |
| **Joe's Drive MK3 开源包** | 2018，Joe's Drive 开源项目 | 全 3D 打印球体内驱、BOM、48 页装配手册、Arduino 五路 PID 固件 | 作为机械 / 装配基线；判定 MK3 为唯一装配目标，重排出 45 类 / 54 件打印、74 项物料、5 份工序文档 |
| **RDK X5 平台与官方资料** | 赛事提供 | Ubuntu + ROS 2、40-pin UART、`rdk-docs` MCP、DDC 黑客松 CLI | 作为决策层；桥接、串口权限与部署步骤写入 `docs/BRINGUP.md` |
| **上游代码的已知缺口** | 上游仓库现状 | Keil 工程引用 `../BSP`、`../APP`、`../CMSIS`、`../FWLib`，这些目录未提交，原工程按现状无法编译 | 不补写、不伪造厂商 BSP；新增 `firmware/core` 不依赖它们，可独立编译验证 |

---

## 5. 现场新增（48 小时）

从 2026-12-05 12:00 起新增、且能在仓库或提交资料里找到证据的部分：

| 方向 | 新增内容 | 证据 |
|---|---|---|
| **固件控制核心** | 增量协议解析、CRC-8、20 种模式管理、安全监控、抗饱和 PID、串级平衡控制、应用调度层 | `firmware/core/`（6 个模块 + 类型定义） |
| **上位机链路** | RDK X5 桥接（串口/TCP、10 Hz 保活、HTTP JSON、网页控制台）；ROS 2 `uart_cmd_vel` 节点与 17 字节二进制协议 | `tools/rdk_bridge.py`、`ros2_ws/src/uart_cmd_vel/`、`docs/UART_CMD_VEL.md` |
| **仿真与测试** | 倒立摆被控对象、闭环演示、TCP 仿真下位机、213 项 C 检查、12 项 Python 测试、HTML 报告 | `firmware/sim/`、`firmware/demo/`、`tests/`、`build/report.html` |
| **协议与文档** | 新 `$CMD,...#` 协议、旧 Yahboom 帧兼容策略、架构与控制律、目标板接入、二进制 CMD_VEL 规范 | `docs/PROTOCOL.md`、`docs/ARCHITECTURE.md`、`docs/BRINGUP.md`、`docs/UART_CMD_VEL.md` |
| **在线演示** | 浏览器内复跑同一套 200 Hz 闭环，支持倾角 / 低压 / 通信故障注入与 13 项场景 | `site/`，<https://darrenpig.github.io/BB8-Remake/> |
| **机械与装配** | MK3 版本判定、45 类 / 54 件打印清单、74 项采购清单、5 份装配 / 验收 / 烧录文档、555 电机 36GP 减速箱支架建模、Ø271 大带轮与图案转接盘 CNC 发件包 | `hardware/assembly/`、`hardware/models/`、`hardware/cnc/` |
| **展示与交付** | 易拉宝、10 页路演 Deck、3 分钟演示视频、AI 开发记录、工程手册 | 工作台提交的 PDF / PPTX / MP4 |

**入库范围**：`hardware/` 收录装配文档、打印/采购清单、关键模型（STL/3MF/3DM）与 CNC 发件包，约 12 MB；完整 STL 集合、工程手册 PDF 与视频源文件仍随工作台资料包提交。仓库只保留可复现的核心部分，符合“公开核心与可复现部分”的提交口径。

### 5.1 本地工作量（可核对）

48 小时内新增的代码、文档与交付物都能在仓库里逐项核对（不含上游 Keil 工程与 `build/` 产物）：

| 模块 | 文件 | 行数 | 产出 |
|---|---:|---:|---|
| 固件控制核心 + 仿真 | 17 | 2,749 | 协议、安全、模式、PID、平衡、应用层、被控对象、闭环演示、TCP 下位机 |
| C 测试 | 1 | 572 | 213 项检查 |
| Python（工具 / 测试 / ROS 2） | 10 | 1,756 | `bb8ctl`、共享协议、RDK 桥接、12 项测试、ROS 2 帧编码与节点 |
| 在线演示 | 5 | 2,794 | 浏览器内 200 Hz 闭环、故障注入、13 项场景、报告页 |
| 协议与接入文档 | 4 | 955 | PROTOCOL / ARCHITECTURE / BRINGUP / UART_CMD_VEL |
| 装配 / CNC / 清单 | 7 | 1,131 | 5 份装配资料、CNC README、出图脚本 |
| README / CHANGELOG | 2 | 700 | 评审口径与版本记录 |
| **合计** | **46 个** | **≈10.6k 行** | 从协议、控制、仿真到装配的完整闭环 |

除代码与文档外，还入库了 **45 类 / 54 件打印件**的工艺参数、**74 项采购物料**、4 个 CNC 文件、2 套切片和 7 张配图。所有数字均可由仓库内文件复算。

### 5.2 结构与硬件

| 全 3D 打印内驱（渲染） | 球壳分片（渲染） | RDK X5 主控（渲染） |
|---|---|---|
| <img src="docs/assets/mech.jpg" width="300" alt="3D 打印内驱总成"> | <img src="docs/assets/shell.jpg" width="270" alt="球壳分片"> | <img src="docs/assets/rdk-x5.jpg" width="300" alt="RDK X5"> |
| PETG 打印件、608ZZ / 6001ZZ 轴承、同步带轮与电机座 | 分片卡扣对位，整球可拆，坏一件不用重打整球 | 决策层载体，40-pin UART 接 STM32 实时层 |

> 三张为项目渲染图（已裁掉「AI生成」水印），用于结构和接口说明；实拍照片待整机装配与上板后替换。

`hardware/` 按“能直接开工”组织：装配总览与工序验收、打印 / 采购清单、555 电机 36GP 减速箱支架（STL / 3DM / 两套切片），以及 Ø271 大带轮和图案转接盘的 CNC 发件包。索引与边界说明见 [`hardware/README.md`](hardware/README.md)。

图案转接盘加工图（1:1，6061-T6，两片同向）：

<img src="hardware/cnc/图案转接盘_加工图.png" width="620" alt="图案转接盘加工图">

**CNC 发件包**：Ø271 大带轮 STEP；转接盘 PDF / PNG / DXF；出图脚本。孔位规则与两个必须复核的分布圆（Ø50 / Ø24）见 [`hardware/cnc/README.md`](hardware/cnc/README.md)。

### 5.3 在线演示

| 首屏 | 闭环仿真台 |
|---|---|
| <img src="docs/assets/site-hero.png" width="420" alt="在线演示首屏"> | <img src="docs/assets/site-sim.png" width="420" alt="在线闭环仿真台"> |
| 200 Hz 控制、13 项场景、5 轴执行 | 真实 CRC 帧、油门 / 转向、故障注入与遥测曲线 |

直接打开：<https://darrenpig.github.io/BB8-Remake/>。页面与 `firmware/core` 共用同一套协议、安全策略与串级 PID 参数。

---

## 6. 测试结果

测试时间：2026-12-07。环境：Windows 11、Python 3.14.2、MSVC（VS2022 Build Tools）。

### 6.1 命令与结果

```bash
python tools/bb8ctl.py test
python -m unittest tests.test_tools tests.test_uart_cmd_vel
python tools/bb8ctl.py demo
python tools/bb8ctl.py e2e
```

```text
# python tools/bb8ctl.py test
checks: 213, failures: 0
c test: PASS
python protocol test: PASS

# python -m unittest tests.test_tools tests.test_uart_cmd_vel
Ran 12 tests in 0.002s
OK

# python tools/bb8ctl.py demo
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

# python tools/bb8ctl.py e2e
e2e: PASS (connected=True, armed=True, speed=0.400 m/s, frames_rx≈25, frames_tx≈24)
```

### 6.2 覆盖范围

| 测试 | 数量 | 覆盖 |
|---|---|---|
| C 单元 / 集成测试 | 213 项 | 协议拆帧、长度 / 字符 / 范围校验、CRC-8、PID 抗饱和、安全锁存 / 瞬态、模式切换、平衡控制、闭环 |
| Python 协议测试 | 8 项 | CRC 向量、流式拆帧、遥测新旧格式、PID 参数范围 |
| ROS 2 帧编码测试 | 4 项 | 协议向量、停车帧、帧布局、小端载荷 |
| 闭环场景 | 13 项 | 行驶跟踪、直立、扰动恢复、倾角 / 低压 / 通信故障、重新 ARM、无 NaN |
| RDK 端到端 | 1 条链路 | HTTP `/arm`、`/cmd` → 桥接 → TCP 仿真下位机 → 遥测回传 |

RDK 端到端验证的实际链路：

```text
HTTP /arm, /cmd
      │
      ▼
tools/rdk_bridge.py ──TCP──► build/bb8_server.exe
      │                         │
      └──── $T 遥测 ◄───────────┘
```

2.2 秒后轮速达到 `0.400 m/s`，说明 RDK 侧命令、10 Hz 保活、协议解析、平衡控制和遥测回传整条链路是通的。

### 6.3 没有验证的部分

以下项目**没有**完成，不能当成已验证：

- STM32 目标板的 Keil 编译、烧录与上板（上游 BSP / APP / CMSIS / FWLib 缺失，本机也没有对应开发板）；
- RDK X5 与 STM32 的真实串口链路（只用 TCP 仿真下位机验证过）；
- `uart_cmd_vel` 二进制链路在真机上的收发（只做了主机侧帧编码与 pty 环回）；
- 实车平衡、转向、飞轮稳定与 PID 整定；
- 3 分钟视频中的运动画面来自仿真与图形渲染，不是实拍。

这些结果验证的是**控制核心与 RDK 桥接在主机 / TCP 仿真中的行为**，不等于实车参数已经调好。实车仍需按 [`docs/BRINGUP.md`](docs/BRINGUP.md) 做传感器标定、电机方向和 PID 整定。

报告示例：`build/report.html`（俯仰角、速度、PWM、电压曲线 + 检查项 / 指标表）。

---

## 7. 复现说明（版本、依赖、硬件连接、运行方法）

### 7.1 版本矩阵

| 组件 | 版本 / 约束 | 本机验证 |
|---|---|---|
| 本仓库 | `v0.4.0-local`（2026-12-07，见 `CHANGELOG.md`） | — |
| 主机系统 | Windows 10 / 11 | Windows 11 |
| Python | 3.10+ | 3.14.2 |
| C 编译器 | MSVC 19.x（VS2022 Build Tools，“使用 C++ 的桌面开发”） | 通过 |
| C 语言标准 | C11 | 通过 |
| RDK X5 | 官方 Ubuntu 镜像 + Python 3.10+ | 未实机 |
| ROS 2 | Humble 或更高（`ament_python` 包） | 未实机，仅主机帧编码测试 |
| 串口 | 115200 8N1 | TCP 仿真链路通过 |
| Keil | 5.x（仅用于上游工程对照） | 未编译 |

### 7.2 依赖

- **主机工具 / 测试**：Python 标准库，无第三方依赖。
- **RDK 串口模式**：`pyserial`（`pip3 install pyserial`）。
- **ROS 2 节点**：`rclpy`、`geometry_msgs`、`python3-serial`。
- **C 控制核心**：无外部依赖，只需要 C11 编译器；可移植到 ARMCC / GCC。
- **机械 / MK3 烧录路线（可选，面向 Mega 2560 原方案）**：Arduino IDE 1.8.19 + `EEPROMex`、`PID_v1`、`EasyTransfer`、`VarSpeedServo`、包内 `RFM69-Modified`、`Adafruit_Soundboard`、`Adafruit_NeoPixel`、`SSD1306Ascii`、`I2Cdev` + `MPU6050`；频段、桥地址和 7 处必改项见 [`hardware/assembly/04_固件烧录与接线.md`](hardware/assembly/04_固件烧录与接线.md)。

### 7.3 硬件连接

**RDK X5 ↔ STM32（ASCII 协议链路）**

| 信号 | RDK X5 侧 | STM32 侧 | 说明 |
|---|---|---|---|
| UART TX | 40-pin UART TX | RX | 3.3 V TTL |
| UART RX | 40-pin UART RX | TX | 3.3 V TTL |
| GND | GND | GND | 必须共地 |
| 供电 | 独立 5 V / 12 V | — | 不要从 STM32 板取大电流 |
| 5 V | **不接** | — | 只接 TX / RX / GND |

- 具体管脚号以 RDK X5 官方 40-pin pinout 为准；不同系统镜像的 UART 设备名可能是 `/dev/ttyS*`，USB-TTL 则是 `/dev/ttyUSB0`。
- 默认 115200 8N1；串口权限：`sudo usermod -aG dialout $USER`，重新登录生效。
- 先用 `python3 -m serial.tools.miniterm /dev/ttyS3 115200` 确认能收到 `$T,...#` 遥测，再启动桥接。

**STM32 ↔ 执行器**

| 外设 | 接口 | 关键点 |
|---|---|---|
| MPU6050 / DMP | I2C | 角度单位 deg，角速度 deg/s，符号与车体前倾一致 |
| 左右电机 + 编码器 | PWM + 方向 + 编码器 | 前进为正；轮速换算到 m/s；PWM 映射到 `-1000..1000` |
| 电池分压 | ADC | 用实测电压，不要用 ADC 原始值 |
| 物理急停 | 串在电机电源 | 独立切断，不依赖软件 |

**机械整机**：按 Joe's Drive MK3 装配，上电顺序、校准菜单和故障对照见 [`hardware/assembly/04_固件烧录与接线.md`](hardware/assembly/04_固件烧录与接线.md)。**先架空车轮、断开电机电源，确认方向与符号后再落地测试。**

### 7.4 运行方法

#### A. 主机一键复现（不需要任何硬件）

```bash
cd BB8-Remake
python tools/bb8ctl.py all
```

`all` 会依次完成：编译 → 213 项 C 检查 → 12 项 Python 测试 → 13 项闭环场景 → RDK 桥接 ↔ TCP 仿真下位机端到端。

产物：

- `build/bb8_tests.exe`：C 测试
- `build/bb8_demo.exe`：闭环演示
- `build/bb8_server.exe`：TCP 仿真下位机
- `build/demo.csv` / `demo.json`：逐 10 ms 的仿真数据与指标
- `build/report.html`：带 SVG 曲线的可视化报告

分步命令：

```bash
python tools/bb8ctl.py build          # 只编译三个可执行文件
python tools/bb8ctl.py test           # 213 项 C 检查 + 12 项 Python 测试
python tools/bb8ctl.py demo           # 跑闭环场景并生成报告
python tools/bb8ctl.py e2e            # RDK 桥接 ↔ TCP 仿真下位机端到端
python tools/bb8ctl.py frame drive --throttle 40 --turn -20
python tools/bb8ctl.py parse "$CMD,MODE,3#"
```

`frame` 默认带 CRC，并自动调用 C 解码器回读校验；`--no-crc` 可关闭。

如果找不到 MSVC：工具会自动通过 `vswhere.exe` 查找；也可以设置环境变量 `VCVARS64` 指向 `vcvars64.bat`。

#### B. RDK X5 侧运行桥接（真实串口）

```bash
# 真实串口（RDK X5 40-pin UART 或 USB-TTL）
python3 tools/rdk_bridge.py --transport serial --serial-port /dev/ttyS3 --baud 115200

# 无硬件：先启动仿真下位机，再用 TCP 连接
python tools/bb8ctl.py e2e
```

默认 HTTP 控制台为 `http://127.0.0.1:8080/`，提供 `/status`、`/cmd`、`/arm`、`/stop`、`/clear`、`/mode`、`/setpid`、`/raw`。桥接会以 10 Hz 重发最后一次运动命令，避免 STM32 的 500 ms 通信超时。

#### C. ROS 2 直接下发（`uart_cmd_vel`）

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

协议细节、字节序和 MCU 解析伪代码见 [`docs/UART_CMD_VEL.md`](docs/UART_CMD_VEL.md)。注意：它与 `$CMD,...#` 链路不互通，二选一。

#### D. 目标板接入

摘要：

1. 把 `firmware/core/*.c` 加入 Keil 工程（原工程使用 StdPeriph，C99 即可）；
2. 在 200 Hz 定时任务里组装 `bb8_sensors_t`（角度用度、角速度用度/秒、轮速用米/秒）；
3. 串口 / BLE 收到的每个字节调用 `bb8_app_rx_byte()`；
4. 调用 `bb8_app_step()`，把返回的 `motors.left/right` 映射到实际 PWM（`-1000..1000`）；
5. 若 `tx_ready`，把 `tx` 原样发出；
6. 先低速、架空测试电机方向与倾角符号，再做 PID 整定。

完整步骤、单位约定、整定顺序和验收清单见 [`docs/BRINGUP.md`](docs/BRINGUP.md)。

---

## 8. 新增文件索引

| 功能 | 位置 | 说明 |
|---|---|---|
| 协议解析器 | `firmware/core/bb8_protocol.*` | 增量状态机、长度/字符/范围校验、CRC-8、新旧协议兼容 |
| 新命令协议 | `docs/PROTOCOL.md` | `$CMD,...#`：行驶、停车、模式、ARM、清故障、PID、标定、自动上报 |
| 安全监控 | `firmware/core/bb8_safety.*` | 倾角、低电压、通信超时、传感器失效、超速；故障锁存/瞬态区分 |
| 运行时模式管理 | `firmware/core/bb8_mode.*` | 20 种模式，支持主机远程切换，或由目标板按键调用 `next/previous` |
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
| 在线演示 | `site/` | 浏览器内 200 Hz 闭环、故障注入、13 项验证场景 |
| 结构与装配 | `hardware/` | 5 份装配文档、打印 / 采购清单、555 电机 36GP 支架、Ø271 大带轮与转接盘 CNC 发件包 |
| 文档与配图 | `docs/`、`docs/assets/` | 协议、架构、目标板接入；系统架构图、渲染图与页面截图 |

上游的 `BB8-Remake/main.c`、`AllHeader.h`、`myenum.h`、Keil 工程文件均未改动，方便对照原始工程。

---

## 9. 目录结构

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
│     ├─ uart_cmd_vel/cmd_vel_uart_node.py  # 订阅、限流、串口写入
│     └─ test_loopback_pty.py               # pty 环回端到端脚本
├─ site/                    # 在线闭环演示（GitHub Pages）
├─ hardware/                # 机械与装配资料
│  ├─ README.md             # 结构件索引、打印 / CNC 要点、边界
│  ├─ assembly/             # 总览、打印 / 采购清单、装配工序、烧录接线
│  ├─ models/               # 555 电机 36GP 减速箱支架（STL / 3DM / 切片 3MF）
│  └─ cnc/                  # Ø271 大带轮 STEP、图案转接盘 DXF / PDF / PNG
├─ docs/
│  ├─ assets/               # 系统架构图、渲染图、在线演示截图
│  ├─ PROTOCOL.md           # 协议规范
│  ├─ UART_CMD_VEL.md       # 二进制 CMD_VEL 下位机协议
│  ├─ ARCHITECTURE.md       # 架构、控制律、单位与符号
│  └─ BRINGUP.md            # STM32 / RDK X5 接入与整定
├─ BB8-Remake/              # 上游 USER 层与 Keil 工程（未改动）
├─ README.md
├─ CHANGELOG.md
└─ LICENSE.txt
```

`build/`、`__pycache__/`、Keil 用户状态文件已在 `.gitignore` 中排除，不进仓库。

---

## 10. 控制核心怎么工作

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

- RDK 负责“去哪里、看什么、说什么”，以 10–30 Hz 下发速度/模式；
- STM32 负责“站不站得住”，以 200 Hz 做平衡、限幅、急停；
- 桥接以 10 Hz 重发最后一次运动命令，500 ms 没有有效帧就触发 `COMM` 停机；
- 没有 RDK 时，任何串口终端/旧 App 仍可直接说同一套协议。

---

## 11. 安全策略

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

## 12. 协议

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

## 13. 已知限制与下一步

- 上游 Keil 工程引用 `../CMSIS`、`../FWLib`、`../BSP`、`../APP`，这些目录未提交；上游 `main.c` 依赖 `intsever.h`、`app_mode.h`、`bsp.h` 等缺失头文件；
- 本次没有补写或伪造那套厂商 BSP，也没有改动上游代码；
- 目标板编译/烧录/实车测试未执行，因为本机没有 Keil、对应开发板和传感器；
- RDK 桥接的 **TCP 仿真链路**已通过端到端验证；真实 RDK X5 + STM32 串口链路尚未上板验证；
- `uart_cmd_vel` 的二进制链路未在真机上验证；仓库内 `firmware/core` 只解析 `$CMD,...#` ASCII 帧，不能直接消费该二进制帧；
- 仿真被控对象是简化的倒立摆模型，用于验证控制/安全逻辑，不是数字孪生；
- 旧协议 PID 写入被禁用；
- 海报与视频沿用 MK3 旧稿的「Mega 2560 / 24 V」表述；本仓库与装配文档以 STM32F103RC、12 V 6S2P 为准，正式发布前需统一口径；
- 主机工具目前面向 Windows + MSVC；控制核心本身是标准 C11，可移植到 ARMCC/GCC，但跨平台构建脚本尚未提供；
- 完整 STL 集合、工程手册 PDF 与视频源文件未入库；`hardware/` 已收录装配文档、关键模型与 CNC 发件包；
- 3 分钟视频是技术拆解与仿真画面，**不是实拍**；RDK 实机效果需在完成上板后补拍。

下一步按优先级：

1. 补齐 STM32 工程依赖，完成编译、烧录与架空测试；
2. 打通 RDK X5 ↔ STM32 真实串口，录一次实机平衡与绕桩；
3. 按 [`docs/BRINGUP.md`](docs/BRINGUP.md) 完成传感器标定与 PID 整定；
4. 将实机数据回灌仿真，校准被控对象模型。

---

## 14. 参考与致谢

- **Joe's Drive MK3**：全 3D 打印 BB-8 内驱的原始机械与 Arduino 方案，本项目的机械与装配基线；
- **Yahboom**：BB-8 平衡车套件与旧版 App 协议，上游代码的来源之一；
- **地瓜机器人 D-Robotics**：RDK X5 平台、RDK 文档与 DDC 2026 黑客松支持；
- 上游仓库作者与所有开源依赖的作者。

---

## 15. License

上游代码与新增代码均按仓库根目录的 MIT License 分发。上游作者与 Yahboom 相关代码的版权归各自作者所有。Joe's Drive 的机械设计版权归原作者所有，本仓库不重复分发其 STL。

---

## English summary

ReMake-BB8 is a 48-hour DDC 2026 hackathon build: a 3D-printed BB-8 body with five actuator channels, an RDK X5 decision layer (10–30 Hz) and an STM32 real-time layer (200 Hz).

- **Use cases**: STEAM teaching, exhibition interaction, a verification base for embodied AI, and open-hardware replication.
- **Architecture**: RDK X5 is the decision layer (vision / voice are planned as constrained MCP tools) and emits speed and mode commands over a CRC-protected UART protocol; the STM32 runs the 200 Hz balance loop, safety supervisor and telemetry.
- **Existing base**: the repository's own 2025 prototype (USER-layer snapshot) and the Joe's Drive MK3 mechanical package (2018); the original Keil project cannot build because its BSP/APP/CMSIS/FWLib layers are not published.
- **Added on site**: a portable control core, RDK bridge, ROS 2 `uart_cmd_vel` node, inverted-pendulum plant, TCP MCU simulator, 213 C checks, 12 Python tests, 13 closed-loop scenarios, docs and an online demo.
- **Verified**: `python tools/bb8ctl.py all` passes on the host; RDK bridge ↔ TCP simulator reaches 0.400 m/s end to end.
- **Not verified**: STM32 target build / flashing, real RDK serial link, binary `uart_cmd_vel` on hardware, and real-vehicle balancing.

Run `python tools/bb8ctl.py all`. Hardware integration is documented in [`docs/BRINGUP.md`](docs/BRINGUP.md).
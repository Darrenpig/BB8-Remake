# STM32 目标板接入与调试

本文说明如何把 `firmware/core` 接到真实的 STM32F103RC 平衡车上。上游仓库没有提交 `BSP/APP/CMSIS/FWLib`，所以这里给的是**接口级接入步骤**，不是可直接编译的完整工程。

> 先架空车轮、断开电机电源，确认方向与符号后再落地测试。

## 1. 需要准备的外设

| 外设 | 用途 | 关键点 |
|---|---|---|
| MPU6050 / DMP | 俯仰角、角速度 | 角度单位 deg，角速度 deg/s，符号与车体前倾一致 |
| 左右电机 + 编码器 | 轮速闭环 | 前进为正；左右轮速换算到 m/s |
| 电机驱动 | PWM + 方向 | 输入范围映射到 `-1000..1000` |
| 电池分压 ADC | 电压监控 | 实测电压，不要用 ADC 原始值 |
| UART / BLE 透传 | 协议 | 与上位机共地；建议 115200 8N1 |
| 物理急停 | 安全 | 独立切断电机电源，不依赖软件 |

### 1.1 RDK X5 硬件连接

![RDK X5 主控](assets/rdk-x5-main-controller.png)

| 信号 | RDK X5 侧 | STM32 侧 | 说明 |
|---|---|---|---|
| UART TX | 40-pin UART TX | RX | 3.3 V TTL |
| UART RX | 40-pin UART RX | TX | 3.3 V TTL |
| GND | GND | GND | 必须共地 |
| 供电 | 独立 5V/12V | — | 不要从 STM32 板取大电流 |

- 具体管脚号以 RDK X5 官方 40-pin pinout 为准；不同系统镜像的 UART 设备名可能是 `/dev/ttyS*`；
- 也可以用 USB-TTL：RDK 侧识别为 `/dev/ttyUSB0`；
- 只接 TX/RX/GND，不要接 5V；
- 默认 115200 8N1，和 STM32 端一致。

检查串口权限：

```bash
ls -l /dev/ttyS* /dev/ttyUSB* 2>/dev/null
sudo usermod -aG dialout $USER   # 重新登录后生效
```

先用 `python3 -m serial.tools.miniterm /dev/ttyS3 115200` 确认能收到 `$T,...#` 遥测，再启动桥接。

### 1.2 RDK 侧桥接部署

```bash
sudo apt update
sudo apt install -y python3-pip
pip3 install pyserial

# 在仓库目录
python3 tools/rdk_bridge.py   --transport serial   --serial-port /dev/ttyS3   --baud 115200   --http-host 127.0.0.1   --http-port 8080
```

默认行为：

- 连接后自动发送 `$CMD,AUTO,1#` 打开遥测；
- 以 10 Hz 重发最后一次 `/cmd` 或 `/stop`，避免 500 ms 通信超时；
- `GET /status` 返回最近遥测；`POST /arm`、`/cmd`、`/stop`、`/clear` 控制车辆；
- 网页控制台：`http://127.0.0.1:8080/`。

systemd 示例（`/etc/systemd/system/bb8-bridge.service`）：

```ini
[Unit]
Description=BB8 RDK bridge
After=network.target

[Service]
Type=simple
WorkingDirectory=/opt/bb8
ExecStart=/usr/bin/python3 /opt/bb8/tools/rdk_bridge.py --transport serial --serial-port /dev/ttyS3 --baud 115200 --http-host 127.0.0.1 --http-port 8080
Restart=always
RestartSec=2

[Install]
WantedBy=multi-user.target
```

```bash
sudo systemctl daemon-reload
sudo systemctl enable --now bb8-bridge
sudo systemctl status bb8-bridge
```

验收：

```bash
curl -s http://127.0.0.1:8080/status
curl -s -X POST http://127.0.0.1:8080/arm -H 'Content-Type: application/json' -d '{}'
curl -s -X POST http://127.0.0.1:8080/cmd -H 'Content-Type: application/json' -d '{"throttle":20,"turn":0}'
curl -s -X POST http://127.0.0.1:8080/stop -H 'Content-Type: application/json' -d '{}'
```

没有硬件时，在电脑上运行：

```bash
python tools/bb8ctl.py e2e
```

它会自动启动 TCP 仿真下位机和桥接，验证 RDK 命令 → 协议 → 平衡 → 遥测整条链路。

### 1.3 ROS 2 直接下发（可选，二进制链路）

如果下位机实现的是 17 字节二进制 `CMD_VEL` 协议（`AA 55 01 0C` + float32 `vx/vy/vomega` + XOR），可以绕过 `rdk_bridge.py`，直接用 ROS 2 节点：

```bash
cd ros2_ws
colcon build --packages-select uart_cmd_vel --symlink-install
source install/setup.bash
ros2 run uart_cmd_vel cmd_vel_uart_node --ros-args -p port:=/dev/ttyS3
```

注意：

- 该链路与 `$CMD,...#` ASCII 协议**不互通**；本仓库 `firmware/core` 只解析 ASCII 帧，要接这个节点需要下位机侧另行实现二进制解析（C 伪代码见 [`UART_CMD_VEL.md`](UART_CMD_VEL.md) §5）；
- 节点没有心跳，话题静默时不下发任何字节，下位机必须自行做 300 ms 超时停车；
- 先架空车轮，用 `ros2 topic pub --once` 发单帧确认方向与符号。

## 2. 把核心加入工程

1. 新建/打开 Keil 工程，器件选 `STM32F103RC`；
2. 把 `firmware/core/*.c` 加入 `APP` 分组；
3. 头文件路径加入 `firmware/core`；
4. 确认编译器支持 C99（ARMCC5 默认支持；GCC 用 `-std=c99` 或更高）；
5. 不需要加入 `firmware/sim` 和 `firmware/demo`，它们只用于主机验证。

核心不依赖 `stm32f10x.h`，因此不会和现有 BSP 冲突。

## 3. 传感器快照

`bb8_app_step()` 只接收一个只读快照，不直接访问硬件：

```c
#include "bb8_app.h"
#include <string.h>

static bb8_sensors_t read_sensors(void)
{
    bb8_sensors_t s;
    float pitch_deg = 0.0f;
    float gyro_dps = 0.0f;
    bool imu_ok;

    memset(&s, 0, sizeof(s));

    imu_ok = MPU6050_Read_Angle(&pitch_deg, &gyro_dps);   /* 换成你的 BSP */
    s.pitch_deg = pitch_deg;
    s.gyro_dps = gyro_dps;

    s.speed_left_mps = encoder_left_mps();                /* 换成你的换算 */
    s.speed_right_mps = encoder_right_mps();
    s.battery_v = battery_voltage();
    s.distance_mm = ultrasonic_distance_mm();
    s.sensor_ok = imu_ok && battery_voltage() > 0.0f;

    return s;
}
```

要求：

- `pitch_deg` 前倾为正；
- `gyro_dps` 与 `pitch_deg` 同向；
- 轮速前进为正，单位 m/s；
- 电压是实际电池电压；
- 任一关键传感器失效时 `sensor_ok = false`，安全层会停机。

如果 MPU6050 安装方向相反，优先在 `read_sensors()` 里取反，不要改控制律。

## 4. 主循环

```c
#include "bb8_app.h"

static bb8_app_t g_app;

void robot_init(void)
{
    bb8_app_config_t cfg;

    bb8_app_defaults(&cfg);
    cfg.tilt_limit_deg = 35.0f;
    cfg.battery_min_v = 10.5f;
    cfg.comm_timeout_ms = 500u;
    cfg.speed_limit_mps = 2.0f;
    cfg.telemetry_period_ms = 1000u;
    cfg.telemetry_crc = true;
    cfg.telemetry_legacy = false;

    bb8_app_init(&g_app, &cfg);
    motor_init();
    uart_init(115200);
}

void robot_loop(void)
{
    static uint32_t last_ms = 0;
    uint32_t now_ms = millis();
    uint8_t byte;
    bb8_sensors_t sensors;
    bb8_app_output_t out;

    if ((uint32_t)(now_ms - last_ms) < 5u) {
        return;
    }
    last_ms = now_ms;

    while (uart_read_byte(&byte)) {
        (void)bb8_app_rx_byte(&g_app, byte, now_ms);
    }

    sensors = read_sensors();
    out = bb8_app_step(&g_app, &sensors, now_ms, 0.005f);

    motor_set(out.motors.left, out.motors.right);

    if (out.tx_ready) {
        uart_write_string(out.tx);
    }
}
```

注意事项：

- 不要在 UART 中断里调用 `bb8_app_step()`；它更新安全/控制状态，应放在主循环；
- 若在中断里收字节，建议用环形缓冲区，主循环取出后逐字节喂给 `bb8_app_rx_byte()`；
- `dt` 必须与实际周期一致；如果主循环抖动大，用定时器捕获真实间隔；
- `now_ms` 必须单调递增，允许 32 位回绕；
- 上电后先收到 `ARM` 才允许运动；调试时可以发送 `$CMD,ARM#`。

## 5. 电机映射

`bb8_motor_cmd_t.left/right` 范围是 `-1000..1000`。映射到实际驱动时：

```c
void motor_set(float left, float right)
{
    int l = (int)(left + (left >= 0 ? 0.5f : -0.5f));
    int r = (int)(right + (right >= 0 ? 0.5f : -0.5f));

    l = clamp_int(l, -1000, 1000);
    r = clamp_int(r, -1000, 1000);

    motor_left_set(l);    /* 方向 + PWM 占空比 */
    motor_right_set(r);
}
```

检查项：

- 正命令 → 车向前；
- 左轮/右轮方向分别正确；
- 死区补偿不要放进核心，放在 `motor_set()`；
- 若驱动器有刹车/滑行模式，确认 `0` 命令是滑行还是刹车；
- 建议加电流限制或软件斜坡，避免堵转。

## 6. 单位换算

编码器 → m/s：

```text
wheel_circumference = 2 * pi * wheel_radius_m
speed_mps = encoder_delta_counts / counts_per_rev / dt * wheel_circumference
```

如果编码器是四倍频，`counts_per_rev` 要按四倍频后的值计算。左右轮半径/减速比不一致时分别换算。

MPU6050：

- DMP 输出通常是整数或 float，确认单位；
- 陀螺仪量程和零偏要先校准；
- 上电静止时做零偏采样，或使用 DMP 的自动零偏；
- 角度安装偏差用 `$CMD,CAL,<deg>#` 或 `cfg.mid_angle_deg` 扣掉。

## 7. PID 整定顺序

默认参数来自仿真模型，实车必须重调。建议：

1. **只立角度环**：`VP=0, VI=0`，从较小的 `AP` 开始，逐步增加 `AD` 抑制摆动；
2. **加一点点速度环**：先 `VP`，再很小的 `VI`；观察是否低频来回；
3. **调转向**：`TP` 从小到大，确认左右差速方向；
4. 每次只改一个参数，记录现象；
5. 用 `$CMD,GETPID#` 读回当前值，避免忘记。

示例：

```text
$CMD,SETPID,AP=0.8,AD=0.15,VP=1.5,VI=0.05,TP=300,TD=0#
$CMD,GETPID#
```

`SETPID` 必须一次给全六个值，避免“只改一个，其余被清零”。

## 8. 安全验收

| 测试 | 操作 | 期望 |
|---|---|---|
| 倾角锁存 | 架空后把车倾斜 > 35° | 电机停，`FAULT` 含 `TILT`；回正后必须 `CLEAR + ARM` |
| 低电压锁存 | 调低电源到 < 10.5 V | 电机停，`FAULT` 含 `BATTERY`；恢复后 `CLEAR + ARM` |
| 通信超时 | ARM 后停止发送 > 500 ms | 电机停，`FAULT` 含 `COMM`；恢复命令后自动解除 |
| 传感器失效 | 拔掉 MPU6050 / 读失败 | 电机停，`FAULT` 含 `SENSOR` |
| 超速 | 手动快速转轮 > 2 m/s | 电机停，`FAULT` 含 `OVERSPEED` |
| 急停 | 按物理急停 | 电机断电 |

建议在台架上先做前五项，再做落地测试。

## 9. 与上游代码的关系

上游 `main.c` 依赖大量未提交的 BSP/APP 头文件，不能和本核心直接“拼”在一个工程里编译。两条路线：

1. **保留上游工程**：补齐厂商 BSP/APP 后，把主循环替换为第 4 节的 `robot_loop()`，逐步删除旧的模式/蓝牙/PID 调用；
2. **新建工程**：只使用 `firmware/core` + 自己的最小 BSP（MPU6050、编码器、PWM、UART、ADC），按第 3–5 节接入，调试链路更短。

无论哪条路线，都不建议继续使用旧 App 的 PID 写入路径；用 `$CMD,SETPID,...` 代替。

## 10. 已知限制

- 本仓库没有厂商 BSP，无法提供可直接烧录的 Keil 工程；
- 没有在真实 STM32F103RC + MPU6050 + 电机上验证；
- 仿真模型不等于实车，PID 默认值仅作起点；
- 非 `NORMAL` 模式只保持原地平衡，循迹/跟随/避障需要额外模式处理器；
- 旧协议 PID 写入被有意忽略。
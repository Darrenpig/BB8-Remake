# Changelog

## v0.4.0-local - 2026-12-07

### Added

- `ros2_ws/src/uart_cmd_vel/`: ROS 2 功能包，订阅 `/cmd_vel`（Twist），按 17 字节二进制 `CMD_VEL` 帧经 UART 下发；`min_interval` 默认 20 ms 限流，串口打开/写入失败自动重试。
- `ros2_ws/src/uart_cmd_vel/uart_cmd_vel/frame.py`: 纯 Python 帧编码器（`AA 55 + TYPE + LEN + float32 LE ×3 + XOR`），与 ROS 依赖解耦，可在主机直接单测。
- `docs/UART_CMD_VEL.md`: 下位机二进制通讯协议规范，含与 `$CMD,...#` ASCII 链路的关系、帧格式、字节序示例和 MCU 解析伪代码。
- `tests/test_uart_cmd_vel.py`: 4 项帧编码测试（协议向量、停车帧、帧布局、小端载荷）。
- `ros2_ws/src/uart_cmd_vel/test_loopback_pty.py`: RDK 侧 pty 环回端到端脚本。
- `hardware/`: 结构件与装配资料入库 —— 5 份装配文档、打印 / 采购清单、555 电机 36GP 减速箱支架（STL / 3DM / 两套切片 3MF）、Ø271 大带轮 STEP 与图案转接盘 CNC 发件包，约 12 MB。
- `hardware/README.md`: 结构件索引、打印工艺、CNC 关键尺寸与未验证边界。
- `docs/assets/`: 封面、内驱 / 球壳 / RDK X5 渲染图、在线演示截图。

### Changed

- README 按 DDC 2026 评审口径重排：应用场景、方案架构、成员贡献、已有基础、现场新增、测试结果，以及版本 / 依赖 / 硬件连接 / 运行方法。
- README 增加 ROS 2 直接下发路径、目录树与已知限制；`docs/PROTOCOL.md`、`docs/BRINGUP.md` 补充二进制链路入口。
- `docs/UART_CMD_VEL.md` 中的源码路径改为仓库相对路径，并注明两条串口链路不可混用。
- README 增加封面横幅、状态徽章、结构渲染图、在线演示截图与“本地工作量”核对表；目录树补充 `hardware/`。

### Verified

- `python -m unittest tests.test_uart_cmd_vel`：4 项通过；协议示例帧逐字节匹配。
- 二进制链路尚未在 RDK X5 与真实下位机上验证；仓库内 `firmware/core` 不解析该二进制帧。

## v0.3.0-local - 2026-12-06

### Added

- RDK X5 two-tier architecture documentation and assets:
  - `docs/assets/rdk-x5-main-controller.png` (cropped project render);
  - `docs/assets/system-architecture.png` (existing system topology);
  - README architecture section with RDK X5 / STM32 role split and timing.
- `tools/bb8_protocol.py`: shared Python frame builder, CRC, stream splitter and telemetry parser.
- `tools/rdk_bridge.py`: RDK-side serial/TCP transport, 10 Hz motion heartbeat, HTTP JSON API and web console.
- `firmware/demo/bb8_server.c`: TCP simulator for the STM32 side.
- `tests/test_tools.py`: 8 Python protocol tests.
- `python tools/bb8ctl.py e2e`: end-to-end RDK bridge ↔ simulator test.
- `poster/assets/rdk-x5.jpg` and poster layout integration (RDK X5 hardware panel).
- `site/`: 在线闭环仿真页（<https://darrenpig.github.io/BB8-Remake/>），复用控制核心参数，可在浏览器里跑协议帧、故障注入与 13 项验证场景。

### Changed

- `tools/bb8ctl.py` now uses the shared protocol module and builds `bb8_server.exe`.
- `all` runs C tests, Python protocol tests, closed-loop demo and RDK e2e.
- README, architecture, protocol and bring-up docs updated from STM32-only to RDK X5 + STM32.

### Verified

- 213 C checks, 8 Python tests, 13 closed-loop checks, RDK TCP e2e at 0.400 m/s.

### Known limitations

- RDK X5 + STM32 hardware serial link is not tested on a real vehicle.
- The poster architecture diagram labels the real-time layer as Mega; the repository targets STM32F103RC with the same protocol boundary.
- The RDK X5 image is a render with the watermark cropped, not a production photo.

## v0.2.0-local - 2026-12-06

### Added

- Portable firmware core under `firmware/core`:
  - incremental protocol parser with bounded buffers, printable-ASCII checks and CRC-8;
  - new `$CMD,...#` command set while keeping legacy Yahboom frame compatibility;
  - safety supervisor with latched tilt/battery faults and transient comm/sensor/overspeed faults;
  - runtime mode manager for the 20 upstream `Car_Mode` values;
  - anti-windup PID and cascaded speed/angle balance controller with feed-forward;
  - application layer (`bb8_app`) that owns parsing, safety, control and telemetry.
- Inverted-pendulum plant model and closed-loop demo under `firmware/{sim,demo}`.
- 213 C checks in `tests/test_core.c` covering protocol, CRC, PID, safety, mode, balance and faults.
- `tools/bb8ctl.py`: MSVC build, test, simulation, frame builder/parser and HTML report.
- Documentation: rewritten `README.md`, `docs/PROTOCOL.md`, `docs/ARCHITECTURE.md`, `docs/BRINGUP.md`.

### Changed

- The upstream USER-layer snapshot and Keil project are intentionally left untouched.

### Fixed

- Replaced the template README with project-specific documentation.
- Legacy PID-write frames are now parsed but deliberately ignored; use bounded `$CMD,SETPID,...` instead.

### Known limitations

- The upstream `../BSP`, `../APP`, `../CMSIS` and `../FWLib` directories are not published, so the Keil target build cannot be reproduced from this repository.
- Target hardware build, flashing and road tests were not performed; host simulation is the verification baseline.
- The plant model is a simplified inverted pendulum, not a digital twin.
- The host build script currently targets Windows with MSVC.

## v1.1.1

### Added or Changed
- Fixed back to top alignment (revert changes)


## v1.1.0

### Added or Changed
- Fixed back to top link alignment deprecated tag, use CSS style instead
- Added contrib.rocks to show top contributors


## v1.0.0

### Added or Changed
- Added this changelog :)
- Fixed typos in both templates
- Back to top links
- Added more "Built With" frameworks/libraries
- Changed table of contents to start collapsed
- Added checkboxes for major features on roadmap

### Removed

- Some packages/libraries from acknowledgements I no longer use
#!/usr/bin/env python3
"""uart_cmd_vel: subscribe /cmd_vel and stream custom frames over UART.

Protocol summary (see docs/UART_CMD_VEL.md for full spec):
  frame = HEAD(2) + TYPE(1) + LEN(1) + PAYLOAD(12) + CHECKSUM(1)
  payload = float32 vx, vy, vomega  (little-endian)
  CHECKSUM = XOR of bytes [TYPE .. PAYLOAD] (14 bytes)
"""

import rclpy
from rclpy.node import Node
from geometry_msgs.msg import Twist

import serial

from .frame import build_cmd_vel_frame


class CmdVelUartNode(Node):

    def __init__(self):
        super().__init__('cmd_vel_uart_node')
        self.declare_parameter('port', '/dev/ttyS1')
        self.declare_parameter('baudrate', 115200)
        self.declare_parameter('topic', 'cmd_vel')
        self.declare_parameter('min_interval', 0.02)  # s, send rate limit

        port = self.get_parameter('port').get_parameter_value().string_value
        baud = self.get_parameter('baudrate').get_parameter_value().integer_value
        topic = self.get_parameter('topic').get_parameter_value().string_value
        self._min_interval = self.get_parameter(
            'min_interval').get_parameter_value().double_value

        self._last_send = self.get_clock().now()
        self._dropped = 0
        self._serial = None
        self._open_serial(port, baud)

        self.sub = self.create_subscription(
            Twist, topic, self._on_cmd_vel, 10)
        self.get_logger().info(
            f'cmd_vel_uart_node: topic=/{topic} port={port} baud={baud}')

    def _open_serial(self, port, baud):
        try:
            self._serial = serial.Serial(port, baud, timeout=0.1)
            self.get_logger().info(f'opened serial {port}@{baud}')
        except (serial.SerialException, OSError) as e:
            self._serial = None
            self.get_logger().error(
                f'cannot open serial {port}@{baud}: {e}; '
                'will retry on next cmd_vel message')

    def _on_cmd_vel(self, msg: Twist):
        # rate limit
        now = self.get_clock().now()
        if (now - self._last_send).nanoseconds * 1e-9 < self._min_interval:
            self._dropped += 1
            return

        frame = build_cmd_vel_frame(
            float(msg.linear.x), float(msg.linear.y),
            float(msg.angular.z))
        try:
            if self._serial is None or not self._serial.is_open:
                self._open_serial(
                    self.get_parameter('port').get_parameter_value().string_value,
                    self.get_parameter('baudrate').get_parameter_value().integer_value)
            if self._serial is None:
                return
            self._serial.write(frame)
            self._serial.flush()
            self._last_send = now
            self._last_sent_frame = frame
            self.get_logger().debug(f'sent frame: {frame.hex(" ")}')
        except (serial.SerialException, OSError) as e:
            self.get_logger().error(f'serial write failed: {e}')
            try:
                if self._serial is not None:
                    self._serial.close()
            except Exception:
                pass
            self._serial = None


def main(args=None):
    rclpy.init(args=args)
    node = CmdVelUartNode()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        if node._serial is not None and node._serial.is_open:
            node._serial.close()
        node.destroy_node()
        try:
            rclpy.shutdown()
        except Exception:
            pass


if __name__ == '__main__':
    main()

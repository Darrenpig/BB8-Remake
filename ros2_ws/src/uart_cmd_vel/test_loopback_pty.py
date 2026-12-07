#!/usr/bin/env python3
"""Loopback e2e test: run cmd_vel_uart_node on a pty pair, publish /cmd_vel,
read the frame back from the pty master and compare with the expected bytes."""
import os, subprocess, sys, time

import rclpy
from rclpy.node import Node
from geometry_msgs.msg import Twist

EXPECTED = bytes.fromhex('aa55010c0000003f000000000000803f8d')

master_fd, slave_fd = os.openpty()
slave_path = os.ttyname(slave_fd)
print('pty slave:', slave_path)

proc = subprocess.Popen(
    ['ros2', 'run', 'uart_cmd_vel', 'cmd_vel_uart_node',
     '--ros-args', '-p', f'port:={slave_path}', '-p', 'min_interval:=0.0'],
    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

rclpy.init()
node = rclpy.create_node('test_pub')
pub = node.create_publisher(Twist, 'cmd_vel', 10)
time.sleep(3.0)
msg = Twist()
msg.linear.x = 0.5
msg.angular.z = 1.0
for _ in range(5):
    pub.publish(msg)
    time.sleep(0.2)

os.set_blocking(master_fd, False)
deadline = time.time() + 5
buf = b''
while time.time() < deadline and len(buf) < len(EXPECTED):
    try:
        buf += os.read(master_fd, 64)
    except BlockingIOError:
        time.sleep(0.05)

print('received:', buf.hex(' '), 'len:', len(buf))
ok = EXPECTED in buf
print('MATCH' if ok else 'MISMATCH, expected:', EXPECTED.hex(' '))

proc.terminate()
try:
    out, _ = proc.communicate(timeout=5)
except subprocess.TimeoutExpired:
    proc.kill()
    out, _ = proc.communicate()
print('--- node log ---')
print(out)
rclpy.shutdown()
os.close(master_fd)
os.close(slave_fd)
sys.exit(0 if ok else 1)

import importlib.util
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FRAME_PY = ROOT / "ros2_ws/src/uart_cmd_vel/uart_cmd_vel/frame.py"

spec = importlib.util.spec_from_file_location("uart_cmd_vel_frame", FRAME_PY)
frame_mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(frame_mod)


class CmdVelFrameTest(unittest.TestCase):
    def test_protocol_vector(self):
        frame = frame_mod.build_cmd_vel_frame(0.5, 0.0, 1.0)
        self.assertEqual(frame.hex(), "aa55010c0000003f000000000000803f8d")

    def test_stop_vector(self):
        frame = frame_mod.build_cmd_vel_frame(0.0, 0.0, 0.0)
        self.assertEqual(frame.hex(), "aa55010c0000000000000000000000000d")

    def test_layout(self):
        frame = frame_mod.build_cmd_vel_frame(1.0, -2.0, 0.25)
        self.assertEqual(len(frame), frame_mod.FRAME_SIZE)
        self.assertEqual(frame[0:2], bytes([0xAA, 0x55]))
        self.assertEqual(frame[2], frame_mod.TYPE_CMD_VEL)
        self.assertEqual(frame[3], frame_mod.PAYLOAD_SIZE)
        self.assertEqual(frame[16], frame_mod.xor_checksum(frame[2:16]))

    def test_little_endian_payload(self):
        vx, vy, vomega = -1.25, 0.75, -3.5
        frame = frame_mod.build_cmd_vel_frame(vx, vy, vomega)
        self.assertEqual(struct.unpack("<fff", frame[4:16]), (vx, vy, vomega))


if __name__ == "__main__":
    unittest.main()
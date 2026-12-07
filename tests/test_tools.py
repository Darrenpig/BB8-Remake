import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import bb8_protocol as proto  # noqa: E402


class ProtocolTest(unittest.TestCase):
    def test_crc_vector(self):
        self.assertEqual(proto.crc8(b"123456789"), 0xF4)

    def test_build_and_validate(self):
        frame = proto.build_drive(40, -20)
        self.assertTrue(frame.startswith("$CMD,DRIVE"))
        self.assertTrue(frame.endswith("#"))
        self.assertEqual(proto.validate_frame(frame), "CMD,DRIVE,THR=40,TURN=-20")

    def test_bad_crc(self):
        frame = proto.build_drive(10, 0)
        broken = frame[:-3] + "00#"
        with self.assertRaises(ValueError):
            proto.validate_frame(broken)

    def test_frame_stream_split(self):
        frame = proto.build_stop().encode("ascii")
        stream = proto.FrameStream()
        self.assertEqual(stream.feed(frame[:4]), [])
        self.assertEqual(stream.feed(frame[4:]), [frame.decode("ascii")])

    def test_telemetry_v2(self):
        telemetry = {
            "pitch_deg": 1.25,
            "gyro_dps": -2.5,
            "speed_left_mps": 0.4,
            "speed_right_mps": 0.35,
            "battery_v": 11.8,
            "distance_mm": 320.0,
            "acceleration_g": 0.0,
            "faults": 0,
            "mode": 0,
            "armed": True,
        }
        body = (
            "T,ANG=1.25,GY=-2.50,SL=0.40,SR=0.35,BAT=11.80,DST=320.0,"
            "ACC=0.00,FAULT=0,MODE=0,ARM=1"
        )
        frame = proto.build_frame(body)
        parsed = proto.parse_telemetry(frame)
        self.assertEqual(parsed["kind"], "v2")
        self.assertAlmostEqual(parsed["pitch_deg"], telemetry["pitch_deg"])
        self.assertAlmostEqual(parsed["speed_left_mps"], telemetry["speed_left_mps"])
        self.assertTrue(parsed["armed"])
        self.assertEqual(parsed["fault_names"], [])

    def test_telemetry_legacy(self):
        parsed = proto.parse_telemetry("$LV0.40,RV0.35,AC0.00,GY-2.50,CSB32.0,VT11.80#")
        self.assertEqual(parsed["kind"], "legacy")
        self.assertAlmostEqual(parsed["speed_left_mps"], 0.4)
        self.assertAlmostEqual(parsed["distance_mm"], 320.0)

    def test_setpid_validation(self):
        frame = proto.build_setpid(1.294, 0.246, 2.96, 0.2, 600, 0)
        self.assertIn("CMD,SETPID", frame)
        with self.assertRaises(ValueError):
            proto.build_setpid(99, 0.246, 2.96, 0.2, 600, 0)

    def test_helpers(self):
        self.assertEqual(proto.fault_names(0x05), ["TILT", "COMM"])
        self.assertEqual(proto.mode_name(3), "WEIGHT")


if __name__ == "__main__":
    unittest.main()
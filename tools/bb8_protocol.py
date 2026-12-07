"""Shared BB8 ASCII protocol helpers.

Used by both the host control tool and the RDK X5 bridge so frame building,
CRC and telemetry parsing never drift apart.
"""

from __future__ import annotations

import re
from typing import Iterable

FRAME_MAX = 95
FAULT_BITS = {
    0x01: "TILT",
    0x02: "BATTERY",
    0x04: "COMM",
    0x08: "SENSOR",
    0x10: "OVERSPEED",
}

MODE_NAMES = {
    0: "NORMAL",
    1: "ULTRASONIC_FOLLOW",
    2: "ULTRASONIC_AVOID",
    3: "WEIGHT",
    4: "PS2",
    5: "LINE_TRACK",
    6: "DIFF_LINE_TRACK",
    7: "K210_QR",
    8: "K210_LINE",
    9: "K210_FOLLOW",
    10: "K210_SELF_LEARN",
    11: "K210_MNIST",
    12: "LIDAR_AVOID",
    13: "LIDAR_FOLLOW",
    14: "LIDAR_ALARM",
    15: "LIDAR_PATROL",
    16: "LIDAR_LINE",
    17: "LIDAR_WALL",
    18: "CCD_LINE",
    19: "ELECTROMAGNETIC_LINE",
}


def crc8(data: bytes) -> int:
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            if crc & 0x80:
                crc = ((crc << 1) ^ 0x07) & 0xFF
            else:
                crc = (crc << 1) & 0xFF
    return crc


def build_frame(body: str, with_crc: bool = True) -> str:
    if not body or any(ord(ch) < 0x20 or ord(ch) > 0x7E for ch in body):
        raise ValueError("frame body must be printable ASCII")
    if "*" in body or "#" in body or "$" in body:
        raise ValueError("frame body contains a reserved character")
    if with_crc:
        checksum = crc8(body.encode("ascii"))
        frame = f"${body}*{checksum:02X}#"
    else:
        frame = f"${body}#"
    if len(frame) > FRAME_MAX:
        raise ValueError("frame exceeds 95 bytes")
    return frame


def _cmd(body: str, with_crc: bool = True) -> str:
    return build_frame(body, with_crc)


def build_drive(throttle: int, turn: int = 0, with_crc: bool = True) -> str:
    if not (-100 <= throttle <= 100 and -100 <= turn <= 100):
        raise ValueError("throttle/turn must be in -100..100")
    return _cmd(f"CMD,DRIVE,THR={int(throttle)},TURN={int(turn)}", with_crc)


def build_stop(with_crc: bool = True) -> str:
    return _cmd("CMD,STOP", with_crc)


def build_mode(mode: int, with_crc: bool = True) -> str:
    if mode not in MODE_NAMES:
        raise ValueError("mode must be in 0..19")
    return _cmd(f"CMD,MODE,{int(mode)}", with_crc)


def build_auto(enabled: bool, with_crc: bool = True) -> str:
    return _cmd(f"CMD,AUTO,{1 if enabled else 0}", with_crc)


def build_clear(with_crc: bool = True) -> str:
    return _cmd("CMD,CLEAR", with_crc)


def build_arm(with_crc: bool = True) -> str:
    return _cmd("CMD,ARM", with_crc)


def build_getpid(with_crc: bool = True) -> str:
    return _cmd("CMD,GETPID", with_crc)


def build_resetpid(with_crc: bool = True) -> str:
    return _cmd("CMD,RESETPID", with_crc)


def build_setpid(
    ap: float,
    ad: float,
    vp: float,
    vi: float,
    tp: float,
    td: float = 0.0,
    with_crc: bool = True,
) -> str:
    limits = ((ap, 0, 10), (ad, 0, 5), (vp, 0, 20), (vi, 0, 10), (tp, 0, 1000), (td, 0, 1000))
    for value, low, high in limits:
        if not low <= float(value) <= high:
            raise ValueError("PID value out of range")
    return _cmd(
        "CMD,SETPID,"
        f"AP={ap},AD={ad},VP={vp},VI={vi},TP={tp},TD={td}",
        with_crc,
    )


class FrameStream:
    """Incrementally split a byte stream into `$...$`-style ASCII frames."""

    def __init__(self, max_len: int = FRAME_MAX) -> None:
        self.max_len = max_len
        self._buf = bytearray()

    def reset(self) -> None:
        self._buf.clear()

    def feed(self, data: bytes | Iterable[int]) -> list[str]:
        frames: list[str] = []
        for raw in data:
            byte = int(raw)
            if byte == ord("$"):
                self._buf = bytearray(b"$")
                continue
            if not self._buf:
                continue
            if byte == ord("#"):
                self._buf.append(byte)
                frames.append(self._buf.decode("ascii", errors="replace"))
                self._buf.clear()
                continue
            if not 0x20 <= byte <= 0x7E:
                self._buf.clear()
                continue
            if len(self._buf) >= self.max_len - 1:
                self._buf.clear()
                continue
            self._buf.append(byte)
        return frames


def validate_frame(frame: str) -> str:
    if len(frame) < 3 or len(frame) > FRAME_MAX:
        raise ValueError("invalid frame length")
    if not frame.startswith("$") or not frame.endswith("#"):
        raise ValueError("frame must start with $ and end with #")
    body = frame[1:-1]
    if any(ord(ch) < 0x20 or ord(ch) > 0x7E for ch in body):
        raise ValueError("frame contains non-printable data")
    star = body.find("*")
    if star >= 0:
        if star + 3 != len(body):
            raise ValueError("CRC must be the last field")
        hex_text = body[star + 1 : star + 3]
        try:
            expected = int(hex_text, 16)
        except ValueError as exc:
            raise ValueError("invalid CRC hex") from exc
        payload = body[:star].encode("ascii")
        actual = crc8(payload)
        if actual != expected:
            raise ValueError(f"CRC mismatch: {actual:02X} != {expected:02X}")
        body = body[:star]
    return body


def parse_telemetry(frame: str) -> dict:
    body = validate_frame(frame)
    if body.startswith("T,"):
        fields: dict[str, str] = {}
        for part in body[2:].split(","):
            if "=" not in part:
                raise ValueError(f"malformed telemetry field: {part}")
            key, value = part.split("=", 1)
            fields[key] = value
        result = {
            "kind": "v2",
            "pitch_deg": float(fields.get("ANG", 0.0)),
            "gyro_dps": float(fields.get("GY", 0.0)),
            "speed_left_mps": float(fields.get("SL", 0.0)),
            "speed_right_mps": float(fields.get("SR", 0.0)),
            "battery_v": float(fields.get("BAT", 0.0)),
            "distance_mm": float(fields.get("DST", 0.0)),
            "acceleration_g": float(fields.get("ACC", 0.0)),
            "faults": int(fields.get("FAULT", 0)),
            "mode": int(fields.get("MODE", 0)),
            "armed": fields.get("ARM", "0") == "1",
            "fault_names": fault_names(int(fields.get("FAULT", 0))),
            "mode_name": mode_name(int(fields.get("MODE", 0))),
            "raw": frame,
        }
        return result

    if body.startswith("LV"):
        result = {"kind": "legacy", "raw": frame}
        patterns = {
            "speed_left_mps": r"LV(-?\d+(?:\.\d+)?)",
            "speed_right_mps": r"RV(-?\d+(?:\.\d+)?)",
            "acceleration_g": r"AC(-?\d+(?:\.\d+)?)",
            "gyro_dps": r"GY(-?\d+(?:\.\d+)?)",
            "distance_cm": r"CSB(-?\d+(?:\.\d+)?)",
            "battery_v": r"VT(-?\d+(?:\.\d+)?)",
        }
        for key, pattern in patterns.items():
            match = re.search(pattern, body)
            if match:
                result[key] = float(match.group(1))
        if "distance_cm" in result:
            result["distance_mm"] = result["distance_cm"] * 10.0
        result.setdefault("faults", 0)
        result.setdefault("armed", False)
        result.setdefault("mode", 0)
        result.setdefault("fault_names", [])
        result.setdefault("mode_name", "UNKNOWN")
        return result

    raise ValueError("not a telemetry frame")


def fault_names(mask: int) -> list[str]:
    return [name for bit, name in FAULT_BITS.items() if mask & bit]


def mode_name(mode: int) -> str:
    return MODE_NAMES.get(mode, "UNKNOWN")
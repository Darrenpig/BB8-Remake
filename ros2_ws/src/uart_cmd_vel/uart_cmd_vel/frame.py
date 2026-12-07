"""CMD_VEL binary frame encoder.

Wire format (17 bytes, see docs/UART_CMD_VEL.md):
  HEAD(2) + TYPE(1) + LEN(1) + PAYLOAD(12) + CHECKSUM(1)
  PAYLOAD = float32 vx, vy, vomega (IEEE 754, little-endian)
  CHECKSUM = XOR of TYPE, LEN and PAYLOAD (14 bytes)
"""

import struct

HEAD = bytes([0xAA, 0x55])
TYPE_CMD_VEL = 0x01
PAYLOAD_SIZE = 12
FRAME_SIZE = 17


def xor_checksum(body: bytes) -> int:
    checksum = 0
    for byte in body:
        checksum ^= byte
    return checksum & 0xFF


def build_cmd_vel_frame(vx: float, vy: float, vomega: float) -> bytes:
    """Build one CMD_VEL protocol frame (17 bytes)."""
    payload = struct.pack('<fff', vx, vy, vomega)
    body = bytes([TYPE_CMD_VEL, PAYLOAD_SIZE]) + payload
    return HEAD + body + bytes([xor_checksum(body)])
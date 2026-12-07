#!/usr/bin/env python3
"""RDK X5 bridge: STM32 serial/TCP <-> JSON HTTP.

Runs on the RDK X5 (or a development PC) and exposes the BB8 control protocol
over a small local HTTP API. The same module works with the TCP simulator
(`bb8_server.exe`) so the RDK side can be tested without hardware.
"""

from __future__ import annotations

import argparse
import json
import socket
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from typing import Callable
from urllib.parse import urlparse

from bb8_protocol import (
    FrameStream,
    build_arm,
    build_auto,
    build_clear,
    build_drive,
    build_getpid,
    build_mode,
    build_resetpid,
    build_setpid,
    build_stop,
    fault_names,
    mode_name,
    parse_telemetry,
    validate_frame,
)

DASHBOARD = """<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>BB8 RDK Bridge</title>
<style>
:root{color-scheme:dark}
body{margin:0;background:#0e1015;color:#f4f2ed;font:14px/1.5 "Segoe UI","Microsoft YaHei",sans-serif}
main{max-width:820px;margin:0 auto;padding:28px 18px 60px}
h1{font-size:24px;margin:0 0 4px}p.sub{color:#9ca3af;margin:0 0 22px}
.card{background:#171a21;border:1px solid #2a2f3a;border-radius:12px;padding:16px;margin-bottom:14px}
.row{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:12px}
.k{color:#9ca3af;font-size:12px}.v{font-size:20px;font-weight:700;margin-top:3px}
input,button{font:inherit;border-radius:8px;border:1px solid #374151;background:#0e1015;color:#f4f2ed;padding:8px 10px}
button{background:#ff5125;border-color:#ff5125;color:#111;font-weight:700;cursor:pointer}
button.alt{background:#2a2f3a;border-color:#374151;color:#f4f2ed}
pre{white-space:pre-wrap;word-break:break-word;color:#cbd5e1;font-size:12px;margin:0}
</style></head>
<body><main>
<h1>BB8 RDK Bridge</h1>
<p class="sub">RDK X5 high-level console · STM32 real-time link</p>
<div class="card"><div class="row">
<div><div class="k">链接</div><div class="v" id="conn">-</div></div>
<div><div class="k">模式</div><div class="v" id="mode">-</div></div>
<div><div class="k">俯仰</div><div class="v" id="pitch">-</div></div>
<div><div class="k">速度</div><div class="v" id="speed">-</div></div>
<div><div class="k">电压</div><div class="v" id="bat">-</div></div>
<div><div class="k">故障</div><div class="v" id="fault">-</div></div>
</div></div>
<div class="card">
<div class="row" style="align-items:end">
<div><div class="k">油门 -100..100</div><input id="thr" value="20" style="width:100%"></div>
<div><div class="k">转向 -100..100</div><input id="turn" value="0" style="width:100%"></div>
<div><button onclick="drive()">行驶</button></div>
<div><button class="alt" onclick="post('/stop')">停车</button></div>
<div><button class="alt" onclick="post('/arm')">ARM</button></div>
<div><button class="alt" onclick="post('/clear')">清故障</button></div>
</div></div>
<div class="card"><div class="k" style="margin-bottom:6px">原始状态</div><pre id="raw">-</pre></div>
</main><script>
async function post(path, body){
  const r = await fetch(path, {method:'POST', headers:{'Content-Type':'application/json'},
    body: body ? JSON.stringify(body) : '{}'});
  const t = await r.text(); document.getElementById('raw').textContent = t;
  setTimeout(poll, 150);
}
function drive(){
  post('/cmd', {throttle:Number(document.getElementById('thr').value),
                turn:Number(document.getElementById('turn').value)});
}
async function poll(){
  try{
    const r = await fetch('/status'); const s = await r.json();
    const t = s.telemetry || {};
    document.getElementById('conn').textContent = s.connected ? '在线' : '离线';
    document.getElementById('mode').textContent = t.mode_name || '-';
    document.getElementById('pitch').textContent = t.pitch_deg === undefined ? '-' : t.pitch_deg.toFixed(2) + '°';
    document.getElementById('speed').textContent = t.speed_left_mps === undefined ? '-' : t.speed_left_mps.toFixed(2) + ' m/s';
    document.getElementById('bat').textContent = t.battery_v === undefined ? '-' : t.battery_v.toFixed(2) + ' V';
    document.getElementById('fault').textContent = (t.fault_names && t.fault_names.length) ? t.fault_names.join(',') : 'NONE';
    document.getElementById('raw').textContent = JSON.stringify(s, null, 2);
  }catch(e){ document.getElementById('conn').textContent = 'HTTP 错误'; }
}
poll(); setInterval(poll, 1000);
</script></body></html>
"""


class Bridge:
    def __init__(
        self,
        auto_on_start: bool = True,
        verbose: bool = False,
        resend_hz: float = 10.0,
    ) -> None:
        self.lock = threading.Lock()
        self.transport = None  # type: ignore[assignment]
        self.telemetry: dict | None = None
        self.last_pid: str | None = None
        self.last_ack: str | None = None
        self.last_rx_monotonic = 0.0
        self.frames_rx = 0
        self.frames_tx = 0
        self.auto_on_start = auto_on_start
        self.verbose = verbose
        self.last_motion_frame: str | None = None
        self.resend_period = 1.0 / resend_hz if resend_hz > 0 else 0.0
        self._stop = threading.Event()
        self._resend_thread: threading.Thread | None = None

    def on_frame(self, frame: str) -> None:
        with self.lock:
            self.frames_rx += 1
            if frame.startswith("$AP"):
                self.last_pid = frame
                return
            if frame in ("$OK#", "$ERR,ARM#"):
                self.last_ack = frame
                return
            try:
                telemetry = parse_telemetry(frame)
            except ValueError:
                return
            self.telemetry = telemetry
            self.last_rx_monotonic = time.monotonic()
            if self.verbose:
                print(
                    f"rx {telemetry['kind']} mode={telemetry.get('mode_name')} "
                    f"pitch={telemetry.get('pitch_deg')} speed={telemetry.get('speed_left_mps')}",
                    flush=True,
                )

    def send(self, frame: str) -> None:
        if self.transport is None:
            raise RuntimeError("transport not ready")
        self.transport.send(frame)
        with self.lock:
            self.frames_tx += 1

    def set_motion(self, frame: str) -> None:
        """Send a motion command and keep it alive at the configured rate."""
        with self.lock:
            self.last_motion_frame = frame
        self.send(frame)

    def _resend_loop(self) -> None:
        while not self._stop.wait(self.resend_period):
            with self.lock:
                frame = self.last_motion_frame
            if frame and self.transport is not None and self.transport.connected:
                try:
                    self.send(frame)
                except ConnectionError:
                    pass

    def start_resend(self) -> None:
        if self.resend_period <= 0.0 or self._resend_thread is not None:
            return
        self._resend_thread = threading.Thread(
            target=self._resend_loop, name="bb8-resend", daemon=True
        )
        self._resend_thread.start()

    def close(self) -> None:
        self._stop.set()

    def status(self) -> dict:
        with self.lock:
            age_ms = (
                int((time.monotonic() - self.last_rx_monotonic) * 1000)
                if self.last_rx_monotonic
                else None
            )
            return {
                "connected": bool(self.transport and self.transport.connected),
                "transport": self.transport.name if self.transport else "none",
                "last_error": self.transport.last_error if self.transport else "",
                "last_rx_age_ms": age_ms,
                "frames_rx": self.frames_rx,
                "frames_tx": self.frames_tx,
                "last_ack": self.last_ack,
                "last_pid": self.last_pid,
                "telemetry": self.telemetry,
            }


class TcpTransport:
    name = "tcp"

    def __init__(self, host: str, port: int, on_frame: Callable[[str], None]) -> None:
        self.host = host
        self.port = port
        self.on_frame = on_frame
        self.connected = False
        self.last_error = ""
        self._stop = threading.Event()
        self._send_lock = threading.Lock()
        self._sock: socket.socket | None = None
        self._thread = threading.Thread(target=self._run, name="bb8-tcp", daemon=True)
        self._thread.start()

    def _run(self) -> None:
        while not self._stop.is_set():
            try:
                sock = socket.create_connection((self.host, self.port), timeout=2.0)
                sock.settimeout(0.5)
                self._sock = sock
                self.connected = True
                self.last_error = ""
                stream = FrameStream()
                while not self._stop.is_set():
                    try:
                        data = sock.recv(512)
                    except socket.timeout:
                        continue
                    if not data:
                        break
                    for frame in stream.feed(data):
                        self.on_frame(frame)
            except OSError as error:
                self.last_error = str(error)
            finally:
                self.connected = False
                if self._sock is not None:
                    try:
                        self._sock.close()
                    except OSError:
                        pass
                    self._sock = None
            if not self._stop.is_set():
                time.sleep(1.0)

    def send(self, frame: str) -> None:
        with self._send_lock:
            if not self.connected or self._sock is None:
                raise ConnectionError(self.last_error or "TCP bridge is offline")
            self._sock.sendall(frame.encode("ascii"))

    def close(self) -> None:
        self._stop.set()
        if self._sock is not None:
            try:
                self._sock.close()
            except OSError:
                pass


class SerialTransport:
    name = "serial"

    def __init__(self, port: str, baud: int, on_frame: Callable[[str], None]) -> None:
        self.port = port
        self.baud = baud
        self.on_frame = on_frame
        self.connected = False
        self.last_error = ""
        self._stop = threading.Event()
        self._send_lock = threading.Lock()
        self._serial = None
        self._thread = threading.Thread(target=self._run, name="bb8-serial", daemon=True)
        self._thread.start()

    def _run(self) -> None:
        try:
            import serial  # type: ignore
        except ImportError:
            self.last_error = "pyserial is not installed"
            return
        while not self._stop.is_set():
            try:
                device = serial.Serial(self.port, self.baud, timeout=0.2)
                self._serial = device
                self.connected = True
                self.last_error = ""
                stream = FrameStream()
                while not self._stop.is_set():
                    data = device.read(256)
                    if data:
                        for frame in stream.feed(data):
                            self.on_frame(frame)
            except Exception as error:  # pyserial raises several types
                self.last_error = str(error)
            finally:
                self.connected = False
                if self._serial is not None:
                    try:
                        self._serial.close()
                    except Exception:
                        pass
                    self._serial = None
            if not self._stop.is_set():
                time.sleep(1.0)

    def send(self, frame: str) -> None:
        with self._send_lock:
            if not self.connected or self._serial is None:
                raise ConnectionError(self.last_error or "serial bridge is offline")
            self._serial.write(frame.encode("ascii"))

    def close(self) -> None:
        self._stop.set()
        if self._serial is not None:
            try:
                self._serial.close()
            except Exception:
                pass


class BridgeServer(ThreadingHTTPServer):
    allow_reuse_address = True
    daemon_threads = True

    def __init__(self, address: tuple[str, int], bridge: Bridge) -> None:
        self.bridge = bridge
        super().__init__(address, BridgeHandler)


class BridgeHandler(BaseHTTPRequestHandler):
    server: BridgeServer

    def log_message(self, format: str, *args: object) -> None:
        if getattr(self.server.bridge, "verbose", False):
            super().log_message(format, *args)

    def _json(self, code: int, payload: dict) -> None:
        data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def _body(self) -> dict:
        length = int(self.headers.get("Content-Length", "0") or 0)
        if length <= 0:
            return {}
        try:
            return json.loads(self.rfile.read(length).decode("utf-8"))
        except (ValueError, UnicodeDecodeError) as exc:
            raise ValueError(f"invalid JSON body: {exc}") from exc

    def do_GET(self) -> None:
        path = urlparse(self.path).path
        bridge = self.server.bridge
        if path == "/":
            page = DASHBOARD.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(page)))
            self.end_headers()
            self.wfile.write(page)
        elif path in ("/status", "/telemetry"):
            self._json(200, bridge.status())
        elif path == "/pid":
            self._json(200, {"pid": bridge.last_pid})
        else:
            self._json(404, {"error": "not found"})

    def do_POST(self) -> None:
        path = urlparse(self.path).path
        bridge = self.server.bridge
        try:
            body = self._body()
            frame: str
            if path == "/cmd":
                frame = build_drive(int(body.get("throttle", 0)), int(body.get("turn", 0)))
                bridge.set_motion(frame)
            elif path == "/stop":
                frame = build_stop()
                bridge.set_motion(frame)
            elif path == "/arm":
                frame = build_arm()
                bridge.set_motion(build_stop())
            elif path == "/clear":
                frame = build_clear()
            elif path == "/auto":
                frame = build_auto(bool(body.get("enabled", True)))
            elif path == "/mode":
                frame = build_mode(int(body.get("mode", 0)))
            elif path == "/getpid":
                frame = build_getpid()
            elif path == "/resetpid":
                frame = build_resetpid()
            elif path == "/setpid":
                frame = build_setpid(
                    float(body["ap"]),
                    float(body["ad"]),
                    float(body["vp"]),
                    float(body["vi"]),
                    float(body["tp"]),
                    float(body.get("td", 0.0)),
                )
            elif path == "/raw":
                frame = str(body.get("frame", ""))
                validate_frame(frame)
            else:
                self._json(404, {"error": "not found"})
                return
            if path not in ("/cmd", "/stop"):
                bridge.send(frame)
            self._json(200, {"ok": True, "frame": frame, "status": bridge.status()})
        except ConnectionError as exc:
            self._json(503, {"ok": False, "error": str(exc)})
        except (ValueError, KeyError, TypeError) as exc:
            self._json(400, {"ok": False, "error": str(exc)})

    def do_OPTIONS(self) -> None:
        self.send_response(204)
        self.send_header("Allow", "GET, POST, OPTIONS")
        self.end_headers()


def wait_connected(transport, timeout: float) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if transport.connected:
            return True
        time.sleep(0.05)
    return False


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="BB8 RDK X5 protocol bridge")
    parser.add_argument("--transport", choices=("tcp", "serial"), default="tcp")
    parser.add_argument("--tcp-host", default="127.0.0.1")
    parser.add_argument("--tcp-port", type=int, default=5555)
    parser.add_argument("--serial-port", default="COM3")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--http-host", default="127.0.0.1")
    parser.add_argument("--http-port", type=int, default=8080)
    parser.add_argument("--no-auto", action="store_true", help="do not enable telemetry on connect")
    parser.add_argument("--resend-hz", type=float, default=10.0,
                        help="re-send the last drive/stop command at this rate (0 disables)")
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--status", action="store_true", help="print one status and exit")
    parser.add_argument("--stop", action="store_true", help="send STOP and exit")
    parser.add_argument("--arm", action="store_true", help="send ARM and exit")
    parser.add_argument("--clear", action="store_true", help="send CLEAR and exit")
    parser.add_argument("--mode", type=int, help="send MODE and exit")
    parser.add_argument("--cmd", nargs=2, type=int, metavar=("THROTTLE", "TURN"))
    parser.add_argument("--raw", help="send a raw frame and exit")
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    bridge = Bridge(
        auto_on_start=not args.no_auto,
        verbose=args.verbose,
        resend_hz=args.resend_hz,
    )

    if args.transport == "tcp":
        transport = TcpTransport(args.tcp_host, args.tcp_port, bridge.on_frame)
    else:
        transport = SerialTransport(args.serial_port, args.baud, bridge.on_frame)
    bridge.transport = transport

    if not wait_connected(transport, 5.0):
        print(f"warning: transport not connected: {transport.last_error}", file=sys.stderr)
    if not args.no_auto and transport.connected:
        try:
            bridge.send(build_auto(True))
        except ConnectionError:
            pass

    one_shot = any((args.status, args.stop, args.arm, args.clear, args.mode is not None,
                    args.cmd is not None, args.raw is not None))
    if one_shot:
        time.sleep(0.4)
        try:
            if args.stop:
                bridge.send(build_stop())
            if args.arm:
                bridge.send(build_arm())
            if args.clear:
                bridge.send(build_clear())
            if args.mode is not None:
                bridge.send(build_mode(args.mode))
            if args.cmd is not None:
                bridge.send(build_drive(args.cmd[0], args.cmd[1]))
            if args.raw is not None:
                validate_frame(args.raw)
                bridge.send(args.raw)
        except (ConnectionError, ValueError) as exc:
            print(f"error: {exc}", file=sys.stderr)
            transport.close()
            return 1
        time.sleep(0.5)
        print(json.dumps(bridge.status(), ensure_ascii=False, indent=2))
        transport.close()
        return 0

    bridge.start_resend()
    server = BridgeServer((args.http_host, args.http_port), bridge)
    print(f"bb8 bridge: {transport.name} -> http://{args.http_host}:{args.http_port}/")
    print(f"  transport: {args.tcp_host}:{args.tcp_port}" if args.transport == "tcp"
          else f"  transport: {args.serial_port} @ {args.baud}")
    print("  POST /cmd {\"throttle\":20,\"turn\":0}  /arm  /stop  /clear  /mode")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        bridge.close()
        server.server_close()
        transport.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
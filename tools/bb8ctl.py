#!/usr/bin/env python3
"""Build, test, simulate and inspect the BB8 host firmware core."""

from __future__ import annotations

import argparse
import csv
import html
import json
import os
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path
from typing import Iterable, Sequence

from bb8_protocol import (
    build_arm,
    build_auto,
    build_clear,
    build_drive,
    build_getpid,
    build_mode,
    build_resetpid,
    build_setpid,
    build_stop,
)

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
CORE = ROOT / "firmware" / "core"
SIM = ROOT / "firmware" / "sim"
DEMO = ROOT / "firmware" / "demo"
TESTS = ROOT / "tests"
TEST_EXE = BUILD / "bb8_tests.exe"
DEMO_EXE = BUILD / "bb8_demo.exe"
SERVER_EXE = BUILD / "bb8_server.exe"

CORE_SOURCES = [
    CORE / "bb8_protocol.c",
    CORE / "bb8_mode.c",
    CORE / "bb8_pid.c",
    CORE / "bb8_safety.c",
    CORE / "bb8_balance.c",
    CORE / "bb8_app.c",
    SIM / "bb8_plant.c",
]


def run(command: Sequence[str], cwd: Path = ROOT, check: bool = False) -> subprocess.CompletedProcess:
    return subprocess.run(
        command,
        cwd=str(cwd),
        check=check,
        capture_output=True,
        text=True,
        encoding="mbcs" if os.name == "nt" else "utf-8",
        errors="replace",
    )


def find_vcvars() -> Path | None:
    env_path = os.environ.get("VCVARS64")
    if env_path and Path(env_path).is_file():
        return Path(env_path)

    program_files_x86 = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"))
    vswhere = program_files_x86 / "Microsoft Visual Studio" / "Installer" / "vswhere.exe"
    if vswhere.is_file():
        result = run(
            [
                str(vswhere),
                "-latest",
                "-products",
                "*",
                "-requires",
                "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                "-property",
                "installationPath",
            ]
        )
        for line in result.stdout.splitlines():
            candidate = Path(line.strip()) / "VC" / "Auxiliary" / "Build" / "vcvars64.bat"
            if candidate.is_file():
                return candidate

    bases = [
        Path(os.environ.get("ProgramFiles", r"C:\Program Files")),
        program_files_x86,
    ]
    for base in bases:
        visual_studio = base / "Microsoft Visual Studio"
        if not visual_studio.is_dir():
            continue
        for vcvars in visual_studio.glob("*/**/VC/Auxiliary/Build/vcvars64.bat"):
            return vcvars
    return None


def quote(path: Path | str) -> str:
    return '"' + str(path) + '"'


def build(verbose: bool = False) -> bool:
    vcvars = find_vcvars()
    if vcvars is None:
        print("error: vcvars64.bat not found.")
        print("Install Visual Studio Build Tools with the C++ workload, or set VCVARS64.")
        return False

    BUILD.mkdir(parents=True, exist_ok=True)
    (BUILD / "obj").mkdir(parents=True, exist_ok=True)

    common = [
        "/nologo",
        "/W4",
        "/WX",
        "/std:c11",
        "/utf-8",
        f"/I{quote(CORE)}",
        f"/I{quote(SIM)}",
        f'/Fo"{BUILD / "obj"}\\\\"',
    ]
    sources = [str(path) for path in CORE_SOURCES]

    lines = [
        "@echo off",
        f'call "{vcvars}"',
        "if errorlevel 1 exit /b 1",
        f'cd /d "{BUILD}"',
    ]

    def compile_line(main_source: Path, output: Path, extra: list[str] | None = None) -> str:
        parts = ["cl", *common, quote(main_source), *[quote(path) for path in sources],
                 f"/Fe:{quote(output)}"]
        if extra:
            parts.extend(extra)
        return " ".join(parts)

    lines.append(compile_line(TESTS / "test_core.c", TEST_EXE))
    lines.append("if errorlevel 1 exit /b 1")
    lines.append(compile_line(DEMO / "bb8_demo.c", DEMO_EXE))
    lines.append("if errorlevel 1 exit /b 1")
    lines.append(compile_line(DEMO / "bb8_server.c", SERVER_EXE, ["/link", "Ws2_32.lib"]))
    lines.append("if errorlevel 1 exit /b 1")
    lines.append("exit /b 0")

    batch = BUILD / "build.bat"
    batch.write_text("\r\n".join(lines) + "\r\n", encoding="ascii")
    result = run(["cmd", "/c", str(batch)])
    if result.returncode != 0 or verbose:
        if result.stdout.strip():
            print(result.stdout.strip())
        if result.stderr.strip():
            print(result.stderr.strip())
    if result.returncode != 0:
        print("build: FAILED")
        return False
    print(f"build: ok ({TEST_EXE.name}, {DEMO_EXE.name}, {SERVER_EXE.name})")
    return True


def ensure_built() -> bool:
    if not (TEST_EXE.is_file() and DEMO_EXE.is_file() and SERVER_EXE.is_file()):
        return build()
    newest_source = 0.0
    candidates = list(CORE.glob("*.c")) + list(CORE.glob("*.h"))
    candidates += list(SIM.glob("*.c")) + list(SIM.glob("*.h"))
    candidates += [TESTS / "test_core.c", DEMO / "bb8_demo.c", DEMO / "bb8_server.c"]
    for path in candidates:
        try:
            newest_source = max(newest_source, path.stat().st_mtime)
        except OSError:
            continue
    oldest_binary = min(
        TEST_EXE.stat().st_mtime, DEMO_EXE.stat().st_mtime, SERVER_EXE.stat().st_mtime
    )
    if newest_source > oldest_binary:
        return build()
    return True


def run_tests() -> bool:
    if not ensure_built():
        return False
    result = run([str(TEST_EXE)])
    output = (result.stdout + result.stderr).strip()
    if output:
        print(output)
    c_ok = result.returncode == 0
    print("c test: " + ("PASS" if c_ok else "FAIL"))

    python_result = run(
        [sys.executable, "-m", "unittest", "discover", "-s", "tests", "-p", "test_*.py"],
        cwd=ROOT,
    )
    python_output = (python_result.stdout + python_result.stderr).strip()
    if python_result.returncode != 0 and python_output:
        print(python_output)
    python_ok = python_result.returncode == 0
    print("python protocol test: " + ("PASS" if python_ok else "FAIL"))
    return c_ok and python_ok


def run_demo() -> bool:
    if not ensure_built():
        return False
    csv_path = BUILD / "demo.csv"
    json_path = BUILD / "demo.json"
    result = run([str(DEMO_EXE), "--csv", str(csv_path), "--json", str(json_path)])
    output = (result.stdout + result.stderr).strip()
    if output:
        print(output)
    if result.returncode != 0:
        print("demo: FAIL")
        return False
    generate_report(csv_path, json_path)
    print(f"demo: PASS (report: {BUILD / 'report.html'})")
    return True


def svg_chart(
    rows: list[dict[str, str]],
    field: str,
    label: str,
    color: str,
    height: int = 170,
    scale: float = 1.0,
) -> str:
    width = 960
    left = 64
    right = 24
    top = 28
    bottom = 30
    plot_width = width - left - right
    plot_height = height - top - bottom

    values = [float(row[field]) * scale for row in rows]
    times = [float(row["t_ms"]) / 1000.0 for row in rows]
    if not values:
        return ""

    low = min(values)
    high = max(values)
    if high - low < 1e-6:
        high = low + 1.0
    padding = (high - low) * 0.12
    low -= padding
    high += padding
    span = high - low
    t_end = times[-1] if times[-1] > 0 else 1.0

    def coord(t: float, value: float) -> tuple[float, float]:
        x = left + (t / t_end) * plot_width
        y = top + (high - value) / span * plot_height
        return x, y

    points = " ".join(
        f"{coord(t, v)[0]:.1f},{coord(t, v)[1]:.1f}" for t, v in zip(times, values)
    )
    zero_y = coord(0.0, 0.0)[1] if low <= 0.0 <= high else None

    parts = [
        f'<svg viewBox="0 0 {width} {height}" role="img" aria-label="{html.escape(label)}">',
        '<g font-family="Segoe UI, Arial, sans-serif" font-size="12">',
        f'<text x="{left}" y="18" fill="#1f2937" font-size="14" font-weight="600">{html.escape(label)}</text>',
        f'<line x1="{left}" y1="{top}" x2="{width - right}" y2="{top}" stroke="#e5e7eb"/>',
        f'<line x1="{left}" y1="{height - bottom}" x2="{width - right}" y2="{height - bottom}" stroke="#e5e7eb"/>',
        f'<text x="8" y="{top + 4}" fill="#6b7280">{high:.2f}</text>',
        f'<text x="8" y="{height - bottom}" fill="#6b7280">{low:.2f}</text>',
    ]
    if zero_y is not None:
        parts.append(
            f'<line x1="{left}" y1="{zero_y:.1f}" x2="{width - right}" y2="{zero_y:.1f}" '
            'stroke="#9ca3af" stroke-dasharray="4 4"/>'
        )
    parts.append(
        f'<polyline points="{points}" fill="none" stroke="{color}" stroke-width="2" '
        'stroke-linejoin="round" stroke-linecap="round"/>'
    )
    for second in range(0, int(t_end) + 1, 2):
        x = left + (second / t_end) * plot_width
        parts.append(
            f'<line x1="{x:.1f}" y1="{height - bottom}" x2="{x:.1f}" '
            f'y2="{height - bottom + 4}" stroke="#9ca3af"/>'
            f'<text x="{x:.1f}" y="{height - 12}" fill="#6b7280" text-anchor="middle">{second}s</text>'
        )
    parts.append("</g></svg>")
    return "\n".join(parts)


def generate_report(csv_path: Path, json_path: Path) -> Path | None:
    if not csv_path.is_file() or not json_path.is_file():
        print("report: skipped (missing demo output)")
        return None

    with csv_path.open("r", encoding="utf-8", newline="") as handle:
        rows = list(csv.DictReader(handle))
    data = json.loads(json_path.read_text(encoding="utf-8"))

    checks = data.get("checks", [])
    metrics = data.get("metrics", {})
    result = data.get("result", "UNKNOWN")
    pass_count = sum(1 for item in checks if item.get("pass"))
    total = len(checks)

    check_rows = "\n".join(
        f'<tr><td>{html.escape(item["name"])}</td>'
        f'<td class="{"ok" if item["pass"] else "bad"}">{"PASS" if item["pass"] else "FAIL"}</td></tr>'
        for item in checks
    )
    metric_rows = "\n".join(
        f"<tr><td>{html.escape(str(key))}</td><td>{html.escape(str(value))}</td></tr>"
        for key, value in metrics.items()
    )

    svg_pitch = svg_chart(rows, "pitch_deg", "Pitch (deg)", "#2563eb")
    svg_speed = svg_chart(rows, "speed_mps", "Speed (m/s)", "#059669")
    svg_pwm = svg_chart(rows, "pwm_left", "Left PWM", "#d97706")
    svg_battery = svg_chart(rows, "battery_v", "Battery (V)", "#7c3aed")

    page = f"""<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>BB8 host verification report</title>
<style>
:root {{ color-scheme: light; }}
* {{ box-sizing: border-box; }}
body {{ margin: 0; background: #f3f4f6; color: #111827;
       font-family: "Segoe UI", "Microsoft YaHei", Arial, sans-serif; }}
main {{ max-width: 1040px; margin: 0 auto; padding: 32px 20px 64px; }}
h1 {{ margin: 0 0 6px; font-size: 28px; }}
p.sub {{ margin: 0 0 24px; color: #6b7280; }}
.cards {{ display: grid; grid-template-columns: repeat(auto-fit, minmax(180px, 1fr));
          gap: 14px; margin-bottom: 22px; }}
.card {{ background: #fff; border: 1px solid #e5e7eb; border-radius: 12px; padding: 16px;
         box-shadow: 0 1px 2px rgba(0,0,0,.04); }}
.card .k {{ color: #6b7280; font-size: 13px; }}
.card .v {{ font-size: 24px; font-weight: 700; margin-top: 6px; }}
.panel {{ background: #fff; border: 1px solid #e5e7eb; border-radius: 12px;
          padding: 12px; margin-bottom: 18px; box-shadow: 0 1px 2px rgba(0,0,0,.04); }}
.panel svg {{ width: 100%; height: auto; display: block; }}
table {{ width: 100%; border-collapse: collapse; font-size: 14px; }}
th, td {{ text-align: left; padding: 8px 10px; border-bottom: 1px solid #e5e7eb; }}
th {{ color: #6b7280; font-weight: 600; }}
.ok {{ color: #047857; font-weight: 700; }}
.bad {{ color: #b91c1c; font-weight: 700; }}
.grid {{ display: grid; grid-template-columns: 1fr 1fr; gap: 18px; }}
@media (max-width: 760px) {{ .grid {{ grid-template-columns: 1fr; }} }}
.badge {{ display: inline-block; padding: 3px 10px; border-radius: 999px;
          font-size: 13px; font-weight: 700; background: {'#dcfce7' if result == 'PASS' else '#fee2e2'};
          color: {'#166534' if result == 'PASS' else '#991b1b'}; }}
</style>
</head>
<body>
<main>
  <h1>BB8 host verification report</h1>
  <p class="sub">Closed-loop simulation with protocol, safety supervisor and balance controller.
     <span class="badge">{html.escape(result)}</span></p>
  <div class="cards">
    <div class="card"><div class="k">Checks passed</div><div class="v">{pass_count} / {total}</div></div>
    <div class="card"><div class="k">Average drive speed</div><div class="v">{metrics.get('average_drive_speed_mps', 'n/a')} m/s</div></div>
    <div class="card"><div class="k">Max pitch (normal)</div><div class="v">{metrics.get('max_pitch_normal_deg', 'n/a')} deg</div></div>
    <div class="card"><div class="k">Telemetry frames</div><div class="v">{metrics.get('telemetry_frames', 'n/a')}</div></div>
  </div>
  <div class="panel">{svg_pitch}</div>
  <div class="panel">{svg_speed}</div>
  <div class="panel">{svg_pwm}</div>
  <div class="panel">{svg_battery}</div>
  <div class="grid">
    <div class="panel">
      <h2>Checks</h2>
      <table><thead><tr><th>Check</th><th>Result</th></tr></thead><tbody>
      {check_rows}
      </tbody></table>
    </div>
    <div class="panel">
      <h2>Metrics</h2>
      <table><thead><tr><th>Metric</th><th>Value</th></tr></thead><tbody>
      {metric_rows}
      </tbody></table>
    </div>
  </div>
</main>
</body>
</html>
"""
    report_path = BUILD / "report.html"
    report_path.write_text(page, encoding="utf-8")
    return report_path


def frame_from_args(args: argparse.Namespace) -> str:
    crc = not args.no_crc
    kind = args.kind
    if kind == "drive":
        return build_drive(args.throttle, args.turn, crc)
    if kind == "stop":
        return build_stop(crc)
    if kind == "mode":
        return build_mode(args.mode, crc)
    if kind == "auto":
        return build_auto(bool(args.enabled), crc)
    if kind == "clear":
        return build_clear(crc)
    if kind == "arm":
        return build_arm(crc)
    if kind == "getpid":
        return build_getpid(crc)
    if kind == "resetpid":
        return build_resetpid(crc)
    if kind == "setpid":
        return build_setpid(
            args.ap, args.ad, args.vp, args.vi, args.tp, args.td, crc
        )
    raise ValueError(f"unknown frame kind: {kind}")


def decode_with_c(frame: str) -> int:
    if not ensure_built():
        return 2
    result = run([str(DEMO_EXE), "--decode", frame])
    output = (result.stdout + result.stderr).strip()
    if output:
        print(output)
    return result.returncode


def command_frame(args: argparse.Namespace) -> int:
    try:
        frame = frame_from_args(args)
    except ValueError as error:
        print(f"error: {error}")
        return 2
    print(frame)
    if not args.no_verify:
        return decode_with_c(frame)
    return 0


def command_parse(args: argparse.Namespace) -> int:
    return decode_with_c(args.frame)


def free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def wait_http_json(url: str, timeout: float = 8.0) -> dict:
    deadline = time.monotonic() + timeout
    last_error = ""
    while time.monotonic() < deadline:
        try:
            with urllib.request.urlopen(url, timeout=1.0) as response:
                return json.loads(response.read().decode("utf-8"))
        except (urllib.error.URLError, ConnectionError, TimeoutError, ValueError) as error:
            last_error = str(error)
            time.sleep(0.15)
    raise RuntimeError(f"HTTP endpoint not ready: {url}: {last_error}")


def post_json(url: str, payload: dict, timeout: float = 3.0) -> dict:
    request = urllib.request.Request(
        url,
        data=json.dumps(payload).encode("utf-8"),
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(request, timeout=timeout) as response:
        return json.loads(response.read().decode("utf-8"))


def run_e2e() -> bool:
    if not ensure_built():
        return False
    server_port = free_port()
    http_port = free_port()
    server_log = ""
    bridge_log = ""
    server = subprocess.Popen(
        [str(SERVER_EXE), "--port", str(server_port)],
        cwd=str(ROOT),
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    bridge = None
    try:
        time.sleep(0.8)
        bridge = subprocess.Popen(
            [
                sys.executable,
                str(ROOT / "tools" / "rdk_bridge.py"),
                "--transport", "tcp",
                "--tcp-port", str(server_port),
                "--http-host", "127.0.0.1",
                "--http-port", str(http_port),
            ],
            cwd=str(ROOT),
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        base = f"http://127.0.0.1:{http_port}"
        status = wait_http_json(base + "/status", timeout=8.0)
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline:
            status = wait_http_json(base + "/status", timeout=2.0)
            if status.get("connected") and status.get("telemetry"):
                break
            time.sleep(0.15)

        post_json(base + "/arm", {})
        post_json(base + "/cmd", {"throttle": 40, "turn": 0})
        time.sleep(2.2)
        status = wait_http_json(base + "/status", timeout=3.0)
        telemetry = status.get("telemetry") or {}
        speed = float(telemetry.get("speed_left_mps", 0.0))
        armed = bool(telemetry.get("armed", False))
        post_json(base + "/stop", {})
        post_json(base + "/clear", {})
        ok = bool(status.get("connected")) and armed and speed > 0.2
        print(
            f"e2e: {'PASS' if ok else 'FAIL'} "
            f"(connected={status.get('connected')}, armed={armed}, speed={speed:.3f} m/s, "
            f"frames_rx={status.get('frames_rx')}, frames_tx={status.get('frames_tx')})"
        )
        return ok
    except (RuntimeError, urllib.error.URLError, KeyError, ValueError) as error:
        print(f"e2e: FAIL ({error})")
        return False
    finally:
        for process in (bridge, server):
            if process is None:
                continue
            process.terminate()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
        if server is not None and server.stdout is not None:
            server_log = server.stdout.read()
        if bridge is not None and bridge.stdout is not None:
            bridge_log = bridge.stdout.read()
        if server_log.strip():
            print("server log:")
            print(server_log.strip()[-2000:])
        if bridge_log.strip():
            print("bridge log:")
            print(bridge_log.strip()[-2000:])


def command_e2e(_: argparse.Namespace) -> int:
    return 0 if run_e2e() else 1


def command_build(args: argparse.Namespace) -> int:
    return 0 if build(verbose=args.verbose) else 1


def command_test(_: argparse.Namespace) -> int:
    return 0 if run_tests() else 1


def command_demo(_: argparse.Namespace) -> int:
    return 0 if run_demo() else 1


def command_all(args: argparse.Namespace) -> int:
    if not build(verbose=False):
        return 1
    if not run_tests():
        return 1
    if not run_demo():
        return 1
    if not args.skip_e2e and not run_e2e():
        return 1
    print("all: PASS")
    return 0


def make_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="BB8 host core build, test and simulation utility"
    )
    sub = parser.add_subparsers(dest="command", required=True)

    build_parser = sub.add_parser("build", help="compile host tests and demo")
    build_parser.add_argument("--verbose", action="store_true")
    build_parser.set_defaults(func=command_build)

    test_parser = sub.add_parser("test", help="run C unit tests")
    test_parser.set_defaults(func=command_test)

    demo_parser = sub.add_parser("demo", help="run closed-loop scenario and report")
    demo_parser.set_defaults(func=command_demo)

    all_parser = sub.add_parser("all", help="build, test, demo and RDK bridge e2e")
    all_parser.add_argument("--skip-e2e", action="store_true")
    all_parser.set_defaults(func=command_all)

    e2e_parser = sub.add_parser("e2e", help="run RDK bridge <-> TCP simulator e2e test")
    e2e_parser.set_defaults(func=command_e2e)

    parse_parser = sub.add_parser("parse", help="decode a frame with the C parser")
    parse_parser.add_argument("frame")
    parse_parser.set_defaults(func=command_parse)

    frame_parser = sub.add_parser("frame", help="build a protocol frame")
    frame_parser.add_argument("--no-crc", action="store_true", help="omit the CRC suffix")
    frame_parser.add_argument("--no-verify", action="store_true", help="skip C decoder check")
    frame_sub = frame_parser.add_subparsers(dest="kind", required=True)

    drive = frame_sub.add_parser("drive")
    drive.add_argument("--throttle", type=int, required=True)
    drive.add_argument("--turn", type=int, default=0)

    frame_sub.add_parser("stop")

    mode = frame_sub.add_parser("mode")
    mode.add_argument("mode", type=int, choices=range(0, 20))

    auto = frame_sub.add_parser("auto")
    auto.add_argument("enabled", type=int, choices=(0, 1))

    frame_sub.add_parser("clear")
    frame_sub.add_parser("arm")
    frame_sub.add_parser("getpid")
    frame_sub.add_parser("resetpid")

    setpid = frame_sub.add_parser("setpid")
    setpid.add_argument("--ap", type=float, required=True)
    setpid.add_argument("--ad", type=float, required=True)
    setpid.add_argument("--vp", type=float, required=True)
    setpid.add_argument("--vi", type=float, required=True)
    setpid.add_argument("--tp", type=float, required=True)
    setpid.add_argument("--td", type=float, default=0.0)

    frame_parser.set_defaults(func=command_frame)
    return parser


def main(argv: Iterable[str] | None = None) -> int:
    parser = make_parser()
    args = parser.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
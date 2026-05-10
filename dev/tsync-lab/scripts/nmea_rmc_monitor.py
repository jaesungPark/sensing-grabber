#!/usr/bin/env python3
"""
GNSS 시리얼에서 NMEA RMC 줄만 골라 출력하고, 주기적으로 수신 Hz를 요약합니다.
rslidar_sdk와 무관 — GNSS 모듈 TX가 PC(USB–TTL 등)로 들어오는 포트에 사용합니다.

Linux only (termios). 포트는 다른 프로세스가 열고 있지 않아야 합니다.

예:
  python3 nmea_rmc_monitor.py --device /dev/ttyACM0 --baud 9600
  python3 nmea_rmc_monitor.py --device /dev/ttyACM0 --baud 38400 --quiet --stats-interval 10
"""

from __future__ import annotations

import argparse
import os
import re
import sys
import time

try:
    import termios  # type: ignore
    import tty  # type: ignore
except ImportError:
    print("This script requires Unix termios (Linux/macOS).", file=sys.stderr)
    sys.exit(1)

# NMEA RMC sentence without trailing CRLF (allows binary before/after on same UART as UBX)
RMC_RE = re.compile(rb"\$[A-Z]{2}RMC,[^\r\n]*")

BAUD_CONST = {
    9600: termios.B9600,
    19200: termios.B19200,
    38400: termios.B38400,
    57600: termios.B57600,
    115200: termios.B115200,
}


def open_serial_raw(path: str, baud: int) -> int:
    if baud not in BAUD_CONST:
        raise SystemExit(f"Unsupported baud {baud}; use one of {sorted(BAUD_CONST)}")
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
    attrs = termios.tcgetattr(fd)
    iflag, oflag, cflag, lflag = 0, 0, 0, 0
    iflag = attrs[0] & ~(termios.IGNBRK | termios.BRKINT | termios.PARMRK | termios.ISTRIP | termios.INLCR | termios.IGNCR | termios.ICRNL | termios.IXON | termios.IXOFF)
    oflag = attrs[1] & ~termios.OPOST
    cflag = attrs[2]
    cflag &= ~(termios.CSIZE | termios.PARENB | termios.CSTOPB | termios.CRTSCTS)
    cflag |= termios.CS8 | termios.CREAD | termios.CLOCAL
    lflag = attrs[3] & ~(termios.ECHO | termios.ECHONL | termios.ICANON | termios.ISIG | termios.IEXTEN)
    attrs[0], attrs[1], attrs[2], attrs[3] = iflag, oflag, cflag, lflag
    attrs[4] = BAUD_CONST[baud]
    attrs[5] = BAUD_CONST[baud]
    attrs[6][termios.VMIN] = 0
    attrs[6][termios.VTIME] = 5
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    return fd


def decode_line(line: bytes) -> str:
    return line.decode("ascii", errors="replace").strip()


def main() -> None:
    ap = argparse.ArgumentParser(description="Print NMEA RMC lines and RMC Hz stats from a serial device.")
    ap.add_argument("--device", "-d", default="/dev/ttyACM0", help="Serial device (default: /dev/ttyACM0)")
    ap.add_argument("--baud", "-b", type=int, default=9600, help="Baud rate (default: 9600)")
    ap.add_argument(
        "--stats-interval",
        type=float,
        default=10.0,
        metavar="SEC",
        help="Print RMC count and Hz every SEC seconds (default: 10)",
    )
    ap.add_argument("--quiet", "-q", action="store_true", help="Only print stats lines, not each RMC")
    ap.add_argument(
        "--duration",
        type=float,
        default=0.0,
        metavar="SEC",
        help="Stop after SEC seconds (0 = run until Ctrl+C)",
    )
    args = ap.parse_args()

    if not os.path.exists(args.device):
        print(f"Device not found: {args.device}", file=sys.stderr)
        sys.exit(1)

    try:
        fd = open_serial_raw(args.device, args.baud)
    except OSError as e:
        print(f"Cannot open {args.device}: {e}", file=sys.stderr)
        sys.exit(1)

    buf = bytearray()
    t0 = time.monotonic()
    t_stats = t0
    rmc_total = 0
    rmc_window = 0
    end_at = t0 + args.duration if args.duration > 0 else None
    max_buf = 256 * 1024

    print(
        f"nmea_rmc_monitor: {args.device} @ {args.baud} — RMC lines below; stats every {args.stats_interval}s (Ctrl+C stop)",
        file=sys.stderr,
    )

    try:
        while True:
            if end_at is not None and time.monotonic() >= end_at:
                break
            chunk = os.read(fd, 4096)
            if not chunk:
                time.sleep(0.01)
                continue
            buf.extend(chunk)
            if len(buf) > max_buf:
                del buf[:-65536]

            last_match_end = 0
            for m in RMC_RE.finditer(buf):
                rmc_total += 1
                rmc_window += 1
                text = decode_line(m.group(0))
                if not args.quiet:
                    print(text, flush=True)
                last_match_end = m.end()

            if last_match_end:
                del buf[:last_match_end]

            now = time.monotonic()
            if now - t_stats >= args.stats_interval:
                dt = now - t_stats
                hz = rmc_window / dt if dt > 0 else 0.0
                print(
                    f"[stats] rmc_in_window={rmc_window}  approx_hz={hz:.3f}  rmc_total={rmc_total}",
                    flush=True,
                )
                t_stats = now
                rmc_window = 0
    except KeyboardInterrupt:
        print("\n[stats] interrupted", file=sys.stderr)
    finally:
        os.close(fd)

    dt = time.monotonic() - t0
    print(f"[stats] done rmc_total={rmc_total} elapsed_s={dt:.1f}", flush=True)


if __name__ == "__main__":
    main()

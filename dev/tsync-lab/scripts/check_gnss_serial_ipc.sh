#!/usr/bin/env bash
# IPC(Ubuntu)에서 GNSS가 USB 시리얼로 데이터를 보내는지 확인합니다.
# CuteCom/gpsd 등이 포트를 잡고 있으면 stty/cat이 실패하거나 바이트가 0일 수 있습니다.
#
# Usage:
#   ./check_gnss_serial_ipc.sh
#   ./check_gnss_serial_ipc.sh /dev/ttyACM0 9600
#
# Env:
#   SAMPLE_SEC   기본 5 — 첫 구간에서 읽을 시간(초)
#   SKIP_SUDO    1 이면 lsof 생략

set -u

DEV="${1:-/dev/ttyACM0}"
BAUD="${2:-9600}"
SAMPLE_SEC="${SAMPLE_SEC:-5}"

if [[ ! -e "$DEV" ]]; then
  echo "NG: device missing: $DEV" >&2
  exit 1
fi

if [[ "${SKIP_SUDO:-0}" != "1" ]] && command -v sudo &>/dev/null; then
  echo "--- sudo lsof \"$DEV\" (other processes = port busy) ---"
  sudo lsof "$DEV" 2>/dev/null || echo "(none or lsof failed)"
  echo "-----------------------------------------------"
fi

if ! stty -F "$DEV" "$BAUD" cs8 -parenb -cstopb raw -echo -echoe -echok 2>/dev/null; then
  echo "NG: stty failed (busy port or permission?). Try: sudo lsof $DEV" >&2
  exit 1
fi

echo "Listening $DEV @ ${BAUD} for ${SAMPLE_SEC}s (raw byte count)..."
BYTES="$(timeout "$SAMPLE_SEC" cat "$DEV" 2>/dev/null | wc -c | tr -d ' ')"
echo "bytes_${SAMPLE_SEC}s=${BYTES:-0}"

if [[ "${BYTES:-0}" -eq 0 ]]; then
  echo "Hint: 0 bytes → wrong baud, wrong /dev, cable/u blox TX not on this port, or another app holds the port."
  exit 2
fi

echo "First ~256 bytes (hex):"
timeout 2 cat "$DEV" 2>/dev/null | head -c 256 | xxd

echo "--- NMEA RMC lines (2s, GP/GN talker) ---"
timeout 2 cat "$DEV" 2>/dev/null | tr '\r' '\n' | grep -a --line-buffered -E '\$[A-Z]{2}RMC,' | head -n 8 || true

echo "Done."

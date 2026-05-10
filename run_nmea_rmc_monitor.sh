#!/usr/bin/env bash
# sensing-grabber 루트에서 NMEA RMC 모니터 실행 (경로 자동).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
exec python3 "$ROOT/dev/tsync-lab/scripts/nmea_rmc_monitor.py" "$@"

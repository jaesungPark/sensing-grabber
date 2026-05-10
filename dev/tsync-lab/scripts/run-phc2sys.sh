#!/usr/bin/env bash
set -euo pipefail

PROFILE="${1:-TSYNC-2026-04}"
LAB_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ENV_FILE="$LAB_ROOT/profiles/${PROFILE}.env"

if [[ ! -f "$ENV_FILE" ]]; then
  echo "프로필 없음: $ENV_FILE" >&2
  exit 1
fi

set -a
# shellcheck source=/dev/null
source "$ENV_FILE"
set +a

CLK="${PHC2SYS_CLOCK:-CLOCK_REALTIME}"
echo "[${DEV_TASK}] phc2sys NIC=$PTP_NIC -> $CLK"

if ! ethtool -T "$PTP_NIC" 2>/dev/null | grep -q 'hardware-transmit'; then
  echo "경고: $PTP_NIC 에 하드웨어 타임스탬프가 없을 수 있음. phc2sys 실패 시 PTP만으로 검증." >&2
fi

exec sudo phc2sys -s "$PTP_NIC" -c "$CLK" -w

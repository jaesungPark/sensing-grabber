#!/usr/bin/env bash
set -euo pipefail

PROFILE="${1:-TSYNC-2026-04}"
LAB_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ENV_FILE="$LAB_ROOT/profiles/${PROFILE}.env"
CONF="$LAB_ROOT/conf/ptp4l-master.${PROFILE}.conf"

if [[ ! -f "$ENV_FILE" ]]; then
  echo "프로필 없음: $ENV_FILE" >&2
  echo "profiles/ 를 복사해 새 ID를 만드세요." >&2
  exit 1
fi
if [[ ! -f "$CONF" ]]; then
  echo "설정 없음: $CONF" >&2
  exit 1
fi

set -a
# shellcheck source=/dev/null
source "$ENV_FILE"
set +a

echo "[${DEV_TASK}] ptp4l NIC=$PTP_NIC domain=$PTP_DOMAIN conf=$CONF"
exec sudo ptp4l -f "$CONF" -i "$PTP_NIC" -m

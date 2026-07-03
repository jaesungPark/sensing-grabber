#!/usr/bin/env bash
# NUVO Step 1 — fusion demo launch
#
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/start_fusion_demo.sh
#
# Step 0: sudo .../nuvo_hw_bootstrap.sh --ptp enp0s31f6 P2P
# (선택) v4l2 확인 후 launch — 수동:
#   v4l2-ctl --stream-mmap --stream-count=5 -d /dev/video0 --verbose
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
SCRIPTS="${ROOT}/fusion-ui/scripts"
VERIFY="${SCRIPTS}/verify_fusion_topics.sh"
SMOKE="${SCRIPTS}/run_wbs_s3_week1_smoke.sh"
RELEASE="${SCRIPTS}/release_camera_devices.sh"
V4L2_DEVICE="${V4L2_DEVICE:-/dev/video0}"

export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-0}"
WEB_PORT="${WEB_PORT:-8080}"
WAIT_SEC="${WAIT_SEC:-45}"

VERIFY_MODE=0
LAUNCH_ARGS=()

for arg in "$@"; do
  case "$arg" in
    --verify) VERIFY_MODE=1 ;;
    -h|--help)
      cat <<EOF
Usage: $0 [--verify] [ros2 launch args...]

  Step 1 after nuvo_hw_bootstrap.sh (Step 0).
  Launches immediately — confirm camera with v4l2-ctl manually if needed.

  --verify   Background launch + smoke, then stop

정본: docs/fusion-nuvo-demo-runbook.md
EOF
      exit 0
      ;;
    *) LAUNCH_ARGS+=("$arg") ;;
  esac
done

set +u
# shellcheck source=/dev/null
source "${ROOT}/tsync-lab/scripts/source_fusion_ws.bash"
set -u

echo "=== NUVO fusion demo (Step 1) ==="
echo "Launch: ros2 launch ros2_camera fusion_nuvo_demo.launch.py ${LAUNCH_ARGS[*]:-}"
echo "Browser: http://<this-host>:${WEB_PORT}/fusion"
echo ""

if fuser -s "${V4L2_DEVICE}" 2>/dev/null; then
  echo "ERROR: ${V4L2_DEVICE} is busy (Device or resource busy)" >&2
  fuser -v "${V4L2_DEVICE}" 2>&1 || true
  echo "" >&2
  echo "Cause: v4l2-ctl or another ros2 launch still holds the camera." >&2
  echo "Fix:" >&2
  echo "  1) Ctrl+C any running v4l2-ctl / start_fusion_demo / multi_camera" >&2
  echo "  2) ${RELEASE} --kill" >&2
  echo "  3) v4l2-ctl finished (5 frames) → then run this script again" >&2
  exit 1
fi

if command -v ros2 >/dev/null 2>&1; then
  if pgrep -f fusion_sync_monitor_node >/dev/null 2>&1; then
    mon_count="$(pgrep -fc fusion_sync_monitor_node 2>/dev/null || echo 1)"
    echo "ERROR: fusion demo already running (fusion_sync_monitor_node process count=${mon_count})" >&2
    pgrep -af fusion_sync_monitor_node >&2 || true
    echo "" >&2
    echo "Fix:" >&2
    echo "  ${RELEASE} --kill" >&2
    echo "  ros2 node list | grep fusion_sync   # must be empty" >&2
    exit 1
  fi
fi

if [[ "${VERIFY_MODE}" -eq 0 ]]; then
  exec ros2 launch ros2_camera fusion_nuvo_demo.launch.py "${LAUNCH_ARGS[@]}"
fi

echo "=== --verify: background launch + checks ==="
ros2 launch ros2_camera fusion_nuvo_demo.launch.py "${LAUNCH_ARGS[@]}" &
LAUNCH_PID=$!
cleanup() {
  kill "${LAUNCH_PID}" 2>/dev/null || true
  wait "${LAUNCH_PID}" 2>/dev/null || true
}
trap cleanup EXIT

echo "Waiting ${WAIT_SEC}s for stack..."
sleep "${WAIT_SEC}"

pass=0
if [[ -x "${SMOKE}" ]]; then
  if WEB_PORT="${WEB_PORT}" "${SMOKE}"; then
    pass=1
  fi
elif [[ -x "${VERIFY}" ]]; then
  NUM_CAMERAS=1 CHECK_GPS="${CHECK_GPS:-0}" "${VERIFY}" 8 && pass=1
  if command -v curl >/dev/null 2>&1; then
    curl -sf --max-time 3 "http://127.0.0.1:${WEB_PORT}/api/sync_status" >/dev/null || pass=0
  fi
else
  echo "ERROR: no verify/smoke script" >&2
  exit 1
fi

exit $((1 - pass))

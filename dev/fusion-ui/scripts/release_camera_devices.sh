#!/usr/bin/env bash
# camera /dev/video* + fusion Web(8080) + stale ROS fusion nodes 점유 해제
#
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/release_camera_devices.sh
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/release_camera_devices.sh --kill
set -uo pipefail

KILL=0
WEB_PORT="${WEB_PORT:-8080}"

for arg in "$@"; do
  case "$arg" in
    --kill) KILL=1 ;;
    -h|--help)
      cat <<EOF
Usage: $0 [--kill]

  Check /dev/video0-3 and Web port ${WEB_PORT} (fusion dashboard).
  --kill  Stop stale fusion launch, monitor, multi_camera, web app.py
          (runs even when video/port already free — clears orphan ROS nodes)
EOF
      exit 0
      ;;
  esac
done

video_busy=0
for dev in /dev/video0 /dev/video1 /dev/video2 /dev/video3; do
  [[ -e "$dev" ]] || continue
  if fuser -s "$dev" 2>/dev/null; then
    video_busy=1
    echo "BUSY video: $dev"
    fuser -v "$dev" 2>&1 || true
  fi
done
if [[ "${video_busy}" -eq 0 ]]; then
  echo "OK: /dev/video0-3 not in use"
fi

web_busy=0
if command -v fuser >/dev/null 2>&1 && fuser -s "${WEB_PORT}/tcp" 2>/dev/null; then
  web_busy=1
  echo "BUSY web: port ${WEB_PORT}"
  fuser -v "${WEB_PORT}/tcp" 2>&1 || true
elif command -v ss >/dev/null 2>&1 && ss -ltn "sport = :${WEB_PORT}" 2>/dev/null | grep -q ":${WEB_PORT}"; then
  web_busy=1
  echo "BUSY web: port ${WEB_PORT} (ss)"
fi
if [[ "${web_busy}" -eq 0 ]]; then
  echo "OK: port ${WEB_PORT} free"
fi

if [[ "${KILL}" -eq 0 ]]; then
  if [[ "${video_busy}" -eq 0 && "${web_busy}" -eq 0 ]]; then
    exit 0
  fi
  echo ""
  echo "Re-run before Step 1:"
  echo "  $0 --kill"
  exit 1
fi

echo "--- stopping fusion / camera / web ---"
pkill -9 -f fusion_sync_monitor_node 2>/dev/null || true
pkill -9 -f stamp_offset_image_node 2>/dev/null || true
pkill -9 -f 'python.*web_dashboard/app.py' 2>/dev/null || true
pkill -9 -f 'python3.*ros2_camera/share/ros2_camera/app.py' 2>/dev/null || true
pkill -9 -f multi_camera_publisher 2>/dev/null || true
pkill -9 -f rslidar_sdk_node 2>/dev/null || true
pkill -9 -f 'ros2 launch ros2_camera fusion_nuvo_demo' 2>/dev/null || true
pkill -9 -f 'ros2 launch ros2_camera fusion_web' 2>/dev/null || true
pkill -9 -f 'ros2 launch ros2_camera fusion_spatial' 2>/dev/null || true
pkill -9 -f 'ros2 launch ros2_camera multi_camera' 2>/dev/null || true
pkill -9 -f 'v4l2-ctl.*video0' 2>/dev/null || true
sleep 1

if command -v fuser >/dev/null 2>&1; then
  sudo fuser -vk /dev/video0 /dev/video1 /dev/video2 /dev/video3 2>/dev/null || true
  sudo fuser -vk "${WEB_PORT}/tcp" 2>/dev/null || true
fi
sleep 1

if command -v ros2 >/dev/null 2>&1; then
  ros2 daemon stop >/dev/null 2>&1 || true
  sleep 1
  ros2 daemon start >/dev/null 2>&1 || true
fi

if pgrep -af fusion_sync_monitor_node >/dev/null 2>&1; then
  echo "WARN: fusion_sync_monitor process still alive:" >&2
  pgrep -af fusion_sync_monitor_node >&2 || true
fi

err=0
if fuser -s /dev/video0 2>/dev/null; then
  echo "ERROR: /dev/video0 still busy" >&2
  fuser -v /dev/video0 2>&1 || true
  err=1
else
  echo "OK: /dev/video0 released"
fi
if fuser -s "${WEB_PORT}/tcp" 2>/dev/null; then
  echo "ERROR: port ${WEB_PORT} still busy" >&2
  err=1
else
  echo "OK: port ${WEB_PORT} released"
fi

if command -v ros2 >/dev/null 2>&1; then
  set +u
  # shellcheck source=/dev/null
  source /opt/ros/humble/setup.bash 2>/dev/null || true
  set -u
  mon_left="$(ros2 node list 2>/dev/null | grep -c '/fusion_sync_monitor_node$' || true)"
  if [[ "${mon_left:-0}" -gt 0 ]]; then
    echo "WARN: ros2 graph still lists fusion_sync_monitor_node (count=${mon_left})" >&2
    echo "      Other host same ROS_DOMAIN_ID? Or wait 5s and: ros2 daemon stop && ros2 daemon start" >&2
  else
    echo "OK: no fusion_sync_monitor_node in graph"
  fi
fi

exit "${err}"

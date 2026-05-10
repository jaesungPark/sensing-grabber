#!/usr/bin/env bash
# bag·오프라인 stamp 비교 전, PTP 유닛·ROS2 사용 가능 여부를 빠르게 확인.
# Usage:
#   source /opt/ros/humble/setup.bash   # 및 필요한 workspace
#   ./pre_bag_check.sh
#   ./pre_bag_check.sh --warn-only      # 실패해도 exit 0 (로그만)

set -euo pipefail

P4L="${TSYNC_PTP4L_UNIT:-tsync-lidar-ptp4l}"
PHC="${TSYNC_PHC2SYS_UNIT:-tsync-lidar-phc2sys}"
WARN_ONLY=0
if [[ "${1:-}" == "--warn-only" ]]; then
  WARN_ONLY=1
fi

fail=0
for u in "$P4L" "$PHC"; do
  if systemctl is-active --quiet "$u" 2>/dev/null; then
    echo "OK: $u is active"
  else
    echo "NG: $u is not active" >&2
    fail=1
  fi
done

if ! command -v ros2 &>/dev/null; then
  echo "NG: 'ros2' not in PATH (source /opt/ros/<distro>/setup.bash?)" >&2
  fail=1
fi

if [[ "$fail" -ne 0 ]]; then
  echo "Suggested:" >&2
  echo "  sudo systemctl start $P4L" >&2
  echo "  sudo systemctl start $PHC" >&2
  echo "  source /opt/ros/humble/setup.bash" >&2
  [[ "$WARN_ONLY" -eq 1 ]] && exit 0
  exit 1
fi

echo "Manual: 라이다 웹/진단 PTP Locked, (실험 구간) NTP off — human check."

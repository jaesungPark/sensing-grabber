#!/usr/bin/env bash
# PTP 점검 후 /camera0/image_raw + /rslidar_points 동시 bag 기록.
# Prereq: source /opt/ros/humble/setup.bash (및 rslidar·ros2_camera workspace)
# Usage:
#   cd ~/bags
#   source /opt/ros/humble/setup.bash
#   source .../robosense_ws/install/setup.bash
#   source .../ros2-4cam/ros2_ws/install/setup.bash
#   ./record_lidar_camera_bag.sh
#   ./record_lidar_camera_bag.sh -o my_session
#   ./record_lidar_camera_bag.sh my_session
#   추가 인자는 ros2 bag record 에 그대로 전달(예: --storage …)
# 환경변수: RECORD_TOPICS (기본: /camera0/image_raw /rslidar_points)

set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
"$SCRIPT_DIR/pre_bag_check.sh"

OUTDIR=""
if [[ "${1:-}" == "-o" && -n "${2:-}" ]]; then
  OUTDIR="$2"
  shift 2
elif [[ -n "${1:-}" && "$1" != -* ]]; then
  OUTDIR="$1"
  shift
fi
[[ -z "$OUTDIR" ]] && OUTDIR="session_$(date +%Y%m%d_%H%M%S)"

read -r -a TA <<< "${RECORD_TOPICS:-/camera0/image_raw /rslidar_points}"
set -x
exec ros2 bag record -o "$OUTDIR" "${TA[@]}" "$@"

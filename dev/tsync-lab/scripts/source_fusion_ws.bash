#!/usr/bin/env bash
# sensing-grabber 공간 퓨전용 ROS2 워크스페이스 source (set -u 셸 안전)
#
#   source ~/works/sensing-grabber/dev/tsync-lab/scripts/source_fusion_ws.bash
#
# 포함: /opt/ros/humble, ros2-4cam/ros2_ws, robosense_ws
set +u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"

if [[ -f /opt/ros/humble/setup.bash ]]; then
  # shellcheck source=/dev/null
  source /opt/ros/humble/setup.bash
else
  echo "ERROR: /opt/ros/humble/setup.bash 없음" >&2
  return 1 2>/dev/null || exit 1
fi

if [[ -f "${ROOT}/ros2-4cam/ros2_ws/install/setup.bash" ]]; then
  # shellcheck source=/dev/null
  source "${ROOT}/ros2-4cam/ros2_ws/install/setup.bash"
else
  echo "ERROR: ros2_camera 미빌드 — cd ${ROOT}/ros2-4cam/ros2_ws && colcon build --packages-select ros2_camera" >&2
  return 1 2>/dev/null || exit 1
fi

if [[ -f "${ROOT}/robosense_ws/install/setup.bash" ]]; then
  # shellcheck source=/dev/null
  source "${ROOT}/robosense_ws/install/setup.bash"
else
  echo "ERROR: robosense_ws 미빌드 — cd ${ROOT}/robosense_ws && colcon build --packages-select spatial_fusion rslidar_sdk timestamp_recorder" >&2
  return 1 2>/dev/null || exit 1
fi

set -u
echo "OK: fusion workspaces sourced (ros2_camera + spatial_fusion + rslidar_sdk)"

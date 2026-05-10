#!/usr/bin/env bash
# =============================================================================
# 카메라 / 라이다 header.stamp 비교 전 **확인 체크리스트** (읽기 전용)
#   - ROS2 실행 중이면 multi_camera_publisher 파라미터 덤프
#   - 저장소 내 cameras.yaml / rslidar config.yaml 요약
#   - bag 오프라인 스크립트 예시
#
# 사용: bash dev/tsync-lab/scripts/verify_timestamp_sync_checklist.sh [BAG_DIR]
# =============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BAG_DIR="${1:-}"

echo "=== 1) 의미 (짧게) ==="
echo "  - bag/스크립트는 **sensor_msgs header.stamp**만 비교합니다."
echo "  - 카메라: V4L2 MMAP+DQBUF ts( true면 ) 또는 cap.read·GST 콜백 직후 **ROS clock**."
echo "  - 라이다: rslidar_sdk **use_lidar_clock** → **센서/디코더 시계**로 PointCloud2 header."
echo ""

echo "=== 2) 저장소 기본 YAML (카메라 camera0) ==="
CAM_YAML="$REPO_ROOT/ros2-4cam/config/cameras.yaml"
if [[ -f "$CAM_YAML" ]]; then
  echo "  파일: $CAM_YAML"
  grep -E "use_v4l2_buffer_timestamp|use_hardware_timestamp|use_opencv_capture|namespace|fps" "$CAM_YAML" | head -40 || true
else
  echo "  (없음) $CAM_YAML"
fi
echo ""

echo "=== 3) 저장소 rslidar_sdk config (use_lidar_clock 등) ==="
LIDAR_YML="$REPO_ROOT/robosense_ws/src/rslidar_sdk/config/config.yaml"
if [[ -f "$LIDAR_YML" ]]; then
  echo "  파일: $LIDAR_YML"
  grep -E "use_lidar_clock|ts_first_point|ros_send_point_cloud_topic" "$LIDAR_YML" || true
else
  echo "  (없음) $LIDAR_YML"
fi
echo ""

echo "=== 4) ROS2 **실행 중**이면: multi_camera_publisher 파라미터 (camera0) ==="
if command -v ros2 &>/dev/null; then
  NODES_OUT=$(ros2 node list 2>/dev/null || true)
  if echo "$NODES_OUT" | grep -q 'multi_camera_publisher'; then
    for k in use_hardware_timestamp use_v4l2_buffer_timestamp use_opencv_capture fps namespace; do
      echo -n "  /multi_camera_publisher cameras.0.$k = "
      ros2 param get /multi_camera_publisher "cameras.0.$k" 2>/dev/null || echo "(get 실패)"
    done
  else
    echo "  (스킵) multi_camera_publisher 노드가 없습니다. 먼저: ros2 launch ros2_camera multi_camera.launch.py"
  fi
else
  echo "  (스킵) ros2 CLI 없음 — source /opt/ros/humble/setup.bash 후 재실행"
fi
echo ""

echo "=== 5) gPTP / phc2sys (참고, 읽기만) ==="
echo "  ptp4l: journalctl -u ptp4l -n 20  또는  ps aux | grep ptp4l"
echo "  PC-ZU 가이드: $REPO_ROOT/docs/PTP-ZU-PC-gPTP-developer-guide.md"
echo ""

echo "=== 6) rosbag2 **오프라인** (인자: bag 디렉터리) ==="
if [[ -n "$BAG_DIR" ]]; then
  if [[ -d "$BAG_DIR" ]]; then
    echo "  BAG: $BAG_DIR"
    PAIRS="$REPO_ROOT/dev/tsync-lab/scripts/check_sync_pairs_cam_30hz.py"
    PREV="$REPO_ROOT/dev/tsync-lab/scripts/check_sync_prev_lidar_cam_30hz.py"
    if [[ -f "$PAIRS" ]]; then
      echo "  --- check_sync_pairs_cam_30hz ---"
      python3 "$PAIRS" "$BAG_DIR" --max-print 5 2>/dev/null | head -25 || echo "  (rosbags/s Python 실패? pip install rosbags)"
    fi
    if [[ -f "$PREV" ]]; then
      echo "  --- check_sync_prev_lidar_cam_30hz (head) ---"
      python3 "$PREV" "$BAG_DIR" --max-print 5 2>/dev/null | head -25 || true
    fi
  else
    echo "  경로 없음: $BAG_DIR"
  fi
else
  echo "  생략. 예:"
  echo "    bash $0 /home/nx/bags/sync_check02"
  echo "  스크립트:"
  echo "    python3 $REPO_ROOT/dev/tsync-lab/scripts/check_sync_pairs_cam_30hz.py  <BAG> --max-print 20"
  echo "    python3 $REPO_ROOT/dev/tsync-lab/scripts/check_sync_prev_lidar_cam_30hz.py <BAG> --max-print 20"
fi
echo ""

echo "=== 7) bag **해석** 팁 ==="
echo "  - **lidar 마지막** 시각 < **cam 첫** 시각 → 구간 **비**겹침(다른 기록/클립)으로 nearest/prev가 한 점에 고정될 수 있음."
echo "  - **겹**침인데 **~20ms** 고정 오프셋 → 퓨전/캘리브 **Δt** 또는 stamp 정의(첫점/캡처) 정리."
echo "  - 상세: $REPO_ROOT/dev/23_timestamp_header_sync_and_1ms.md"
echo ""
echo "끝."

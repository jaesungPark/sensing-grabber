#!/usr/bin/env bash
# ROS2 fusion preview 토픽 검증 — multi_camera + rslidar 기동 후 실행
# 사용: ./verify_fusion_topics.sh [대기초]
# 종료: 0=필수 토픽 모두 hz 관측, 1=실패

set -uo pipefail

WAIT_SEC="${1:-8}"
MIN_HZ_CAM="${MIN_HZ_CAM:-1.0}"
MIN_HZ_LIDAR="${MIN_HZ_LIDAR:-1.0}"
MIN_HZ_GPS="${MIN_HZ_GPS:-0.5}"
CHECK_GPS="${CHECK_GPS:-1}"
GPS_TOPIC="${GPS_TOPIC:-/gps/fix}"
GPS_CHECK_FIRST="${GPS_CHECK_FIRST:-1}"
# 1채널만 띄운 경우: NUM_CAMERAS=1 ./verify_fusion_topics.sh
NUM_CAMERAS="${NUM_CAMERAS:-4}"

if ! command -v ros2 >/dev/null 2>&1; then
  echo "ERROR: ros2 없음. source /opt/ros/humble/setup.bash 및 워크스페이스 install/setup.bash"
  exit 1
fi

echo "=== fusion 토픽 검증 (대기 ${WAIT_SEC}s) ==="
sleep "${WAIT_SEC}"

ros2 daemon stop >/dev/null 2>&1 || true
sleep 1
ros2 daemon start >/dev/null 2>&1 || true
sleep 1

fail=0

check_hz() {
  local topic="$1"
  local min_hz="$2"
  echo ""
  echo "--- ${topic} ---"
  if ! ros2 topic list | grep -qx "${topic}"; then
    echo "FAIL: 토픽 없음"
    fail=1
    return
  fi
  local out
  out="$(timeout 12 ros2 topic hz "${topic}" 2>&1 | tail -5)" || true
  echo "${out}"
  if echo "${out}" | grep -q "average rate"; then
    rate="$(echo "${out}" | grep "average rate" | tail -1 | sed -n 's/.*average rate: \([0-9.]*\).*/\1/p')"
    if [[ -n "${rate}" ]]; then
      awk -v r="${rate}" -v m="${min_hz}" 'BEGIN { exit (r+0 >= m+0) ? 0 : 1 }' && echo "PASS (>= ${min_hz} Hz)" || {
        echo "FAIL: rate ${rate} < ${min_hz}"
        fail=1
      }
    else
      echo "WARN: rate 파싱 실패 (메시지는 있을 수 있음)"
    fi
  else
    echo "FAIL: hz 출력 없음 (publisher 미기동 또는 QoS 불일치)"
    fail=1
  fi
}

check_gps_fix() {
  if [[ "${CHECK_GPS}" != "1" ]]; then
    echo ""
    echo "--- ${GPS_TOPIC} --- SKIP (CHECK_GPS=0)"
    return
  fi
  echo ""
  echo "--- ${GPS_TOPIC} ---"
  if ! ros2 topic list | grep -qx "${GPS_TOPIC}"; then
    echo "FAIL: GPS 토픽 없음 (F: gps_source:=serial, Publisher 1개만)"
    fail=1
    return
  fi
  pub_count="$(ros2 topic info "${GPS_TOPIC}" 2>/dev/null | sed -n 's/Publisher count: //p' | head -1)"
  echo "Publisher count: ${pub_count:-?}"
  if [[ "${pub_count:-0}" -eq 0 ]]; then
    echo "FAIL: publisher 없음 — F 창(gps_source:=serial) 확인"
    fail=1
    return
  fi

  local out
  out="$(timeout 20 ros2 topic hz "${GPS_TOPIC}" 2>&1 | tail -8)" || true
  echo "${out}"
  if echo "${out}" | grep -q "average rate"; then
    rate="$(echo "${out}" | grep "average rate" | tail -1 | sed -n 's/.*average rate: \([0-9.]*\).*/\1/p')"
    if [[ -n "${rate}" ]]; then
      awk -v r="${rate}" -v m="${MIN_HZ_GPS}" 'BEGIN { exit (r+0 >= m+0) ? 0 : 1 }' && echo "PASS (>= ${MIN_HZ_GPS} Hz)" || {
        echo "FAIL: GPS rate ${rate} < ${MIN_HZ_GPS}"
        fail=1
      }
    else
      echo "WARN: GPS rate 파싱 실패"
    fi
  else
    echo "WARN: GPS hz 없음 — echo fallback 시도"
    local echo_out
    echo_out="$(timeout 15 ros2 topic echo "${GPS_TOPIC}" --once 2>&1)" || true
    if echo "${echo_out}" | grep -qE 'latitude:|longitude:'; then
      echo "${echo_out}" | grep -E 'latitude:|longitude:|status:' | head -5
      echo "PASS (echo fallback — fix 수신 OK)"
    else
      echo "FAIL: GPS 메시지 없음 (F·USB replug·serial 스트림 확인)"
      fail=1
    fi
  fi
}

if [[ "${GPS_CHECK_FIRST}" == "1" && "${CHECK_GPS}" == "1" ]]; then
  check_gps_fix
fi

for ((i = 0; i < NUM_CAMERAS; i++)); do
  check_hz "/camera${i}/image_raw" "${MIN_HZ_CAM}"
done
check_hz "/rslidar_points" "${MIN_HZ_LIDAR}"

if [[ "${GPS_CHECK_FIRST}" != "1" && "${CHECK_GPS}" == "1" ]]; then
  check_gps_fix
fi

echo ""
if [[ "${fail}" -eq 0 ]]; then
  echo "=== 전체 PASS ==="
  exit 0
fi
echo "=== FAIL — launch·V4L2 게이트·라이다 launch·F GPS 확인 ==="
exit 1

#!/usr/bin/env bash
# v4l2-ctl 전에 /dev/video* 점유 여부 확인 (ROS 카메라 노드 등이 장치를 열면
# v4l2-ctl이 대기하거나 출력이 거의 없을 수 있음).
set -euo pipefail

echo "=== V4L2 장치 점유 확인 ==="
for dev in /dev/video*; do
  [[ -e "$dev" ]] || continue
  echo ""
  echo "-- $dev"
  if command -v fuser >/dev/null 2>&1; then
    if fuser "$dev" >/dev/null 2>&1; then
      echo "  [점유됨] fuser:"
      fuser -v "$dev" 2>&1 || true
    else
      echo "  [비어 있음] fuser로 점유 프로세스 없음"
    fi
  else
    echo "  (fuser 없음 — procps 설치 권장)"
  fi
  if command -v lsof >/dev/null 2>&1; then
    out=$(lsof "$dev" 2>/dev/null || true)
    if [[ -n "$out" ]]; then
      echo "  lsof:"
      echo "$out"
    fi
  fi
done

echo ""
echo "=== v4l2-ctl 빠른 점검 (장치가 비어 있을 때만) ==="
echo "  v4l2-ctl -d /dev/video0 --all"
echo "  v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=5 --stream-to=/tmp/v4l2_test.raw --verbose"
echo "  (스트림 전 dmesg -w 별 터미널에서 커널 로그 확인)"

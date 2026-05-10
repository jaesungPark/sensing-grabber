#!/usr/bin/env bash
# CoaxCapture 4채널: 모듈 로드 → 카드 초기화 → guvcview x4
set -euo pipefail
cd "$(dirname "$0")"

echo "[CoaxCapture] load_modules.sh ..."
sudo ./load_modules.sh

echo "[CoaxCapture] pcie_init_card0.sh ..."
sudo ./pcie_init_card0.sh

echo "[CoaxCapture] guvcview (video0~3) ..."
guvcview -d /dev/video0 &
guvcview -d /dev/video1 &
guvcview -d /dev/video2 &
exec guvcview -d /dev/video3

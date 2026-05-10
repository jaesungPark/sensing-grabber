#!/bin/bash
# CCG3 카메라 영상 표시 스크립트
# 사용법: ./start_view_all_cameras.sh [채널수]
#   예: ./start_view_all_cameras.sh     → 8채널 (기본)
#       ./start_view_all_cameras.sh 3   → 3채널 (Video0,1,2만)

# 스크립트가 있는 디렉토리로 이동
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

# 옵션: 첫 번째 인자로 채널 수 지정 (기본 8)
NUM_CAMERAS="${1:-8}"

# 드라이버 로드
echo "드라이버 로드 중..."
sudo "$SCRIPT_DIR/load_modules.sh"

if [ $? -ne 0 ]; then
    echo "드라이버 로드 실패!"
    exit 1
fi

# 카드 초기화
echo "카드 초기화 중..."
sudo "$SCRIPT_DIR/pcie_init_card0.sh"

if [ $? -ne 0 ]; then
    echo "카드 초기화 실패!"
    exit 1
fi

# 카메라 영상 표시 (채널 수 전달)
echo "카메라 영상 표시 중... (채널 수: $NUM_CAMERAS)"

# OpenCV 설치 확인
if ! python3 -c "import cv2" 2>/dev/null; then
    echo "오류: OpenCV (cv2)가 설치되어 있지 않습니다."
    echo "다음 명령으로 설치하세요:"
    echo "  sudo apt update"
    echo "  sudo apt install -y python3-opencv"
    exit 1
fi

python3 view_all_cameras.py "$NUM_CAMERAS"



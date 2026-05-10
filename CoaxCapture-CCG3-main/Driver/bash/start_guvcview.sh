#!/bin/bash
# CCG3-8H 카메라 guvcview 실행 스크립트

# 스크립트가 있는 디렉토리로 이동
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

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

# guvcview 실행 (모든 카메라)
echo "카메라 영상 시작 중..."
echo "video0 ~ video7 모두 실행합니다..."

# guvcview 설치 확인
if ! command -v guvcview &> /dev/null; then
    echo "오류: guvcview가 설치되어 있지 않습니다."
    echo "다음 명령으로 설치하세요:"
    echo "  sudo apt update"
    echo "  sudo apt install -y guvcview"
    exit 1
fi

# 각 카메라를 백그라운드로 실행
guvcview -d /dev/video0 &
guvcview -d /dev/video1 &
guvcview -d /dev/video2 &
guvcview -d /dev/video3 &
guvcview -d /dev/video4 &
guvcview -d /dev/video5 &
guvcview -d /dev/video6 &
guvcview -d /dev/video7 &

echo "모든 카메라 창이 열렸습니다."
echo "종료하려면 각 창을 닫거나 Ctrl+C를 누르세요."

# 모든 프로세스가 종료될 때까지 대기
wait


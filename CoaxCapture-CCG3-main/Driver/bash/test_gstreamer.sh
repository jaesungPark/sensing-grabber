#!/bin/bash
# GStreamer를 사용한 카메라 영상 테스트 스크립트

# 사용법: ./test_gstreamer.sh [device] [width] [height]
# 예: ./test_gstreamer.sh /dev/video0 1920 1080

DEVICE=${1:-/dev/video0}
WIDTH=${2:-1920}
HEIGHT=${3:-1536}

echo "=== GStreamer 카메라 테스트 ==="
echo "디바이스: $DEVICE"
echo "해상도: ${WIDTH}x${HEIGHT}"
echo ""

# GStreamer 설치 확인
if ! command -v gst-launch-1.0 &> /dev/null; then
    echo "❌ 오류: gst-launch-1.0가 설치되어 있지 않습니다."
    echo "다음 명령으로 설치하세요:"
    echo "  sudo apt update"
    echo "  sudo apt install -y gstreamer1.0-tools gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad"
    exit 1
fi

# 디바이스 존재 확인
if [ ! -e "$DEVICE" ]; then
    echo "❌ 오류: $DEVICE가 존재하지 않습니다."
    echo "   - 카드 초기화(sudo ./pcie_init_card0.sh)를 실행했는지 확인하세요"
    exit 1
fi

echo "✅ GStreamer 테스트 시작..."
echo "   종료하려면 Ctrl+C를 누르세요"
echo ""

# GStreamer 파이프라인 실행
gst-launch-1.0 v4l2src device=$DEVICE ! \
    video/x-raw,format=UYVY,width=$WIDTH,height=$HEIGHT ! \
    videoconvert ! \
    autovideosink

echo ""
echo "테스트 완료"



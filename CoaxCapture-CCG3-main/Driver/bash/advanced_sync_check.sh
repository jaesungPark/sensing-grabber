#!/bin/bash
# 고급 카메라 동기화 및 트리거 지연 확인 스크립트

echo "==================================================================="
echo "        고급 카메라 동기화 및 트리거 지연 확인 테스트"
echo "==================================================================="
echo ""

# 1. 카메라 기본 정보 확인
echo "1️⃣  카메라 기본 정보 확인"
echo "-------------------------------------------------------------------"
for i in 0 1 2 3; do
    if [ -e /dev/video$i ]; then
        echo "📹 Video$i:"
        v4l2-ctl -d /dev/video$i -D 2>/dev/null | grep -E "Card type|Driver name"
        v4l2-ctl -d /dev/video$i --get-fmt-video 2>/dev/null | grep -E "Width|Height|Pixel Format"
        echo ""
    else
        echo "❌ Video$i: 장치 없음"
        echo ""
    fi
done

# 2. 현재 FPS 설정 확인
echo ""
echo "2️⃣  FPS 설정 확인"
echo "-------------------------------------------------------------------"
for i in 0 1 2 3; do
    if [ -e /dev/video$i ]; then
        echo "Video$i:"
        v4l2-ctl -d /dev/video$i --get-parm 2>/dev/null
        echo ""
    fi
done

# 3. 동시 프레임 캡처 테스트 (타임스탬프 비교)
echo ""
echo "3️⃣  동시 프레임 캡처 및 타임스탬프 비교"
echo "-------------------------------------------------------------------"
echo "10개 프레임 캡처 중..."
echo ""

# 임시 디렉토리 생성
TEMP_DIR="/tmp/camera_sync_test_$$"
mkdir -p "$TEMP_DIR"
cd "$TEMP_DIR"

# 동시 캡처 시작
echo "캡처 시작 시간: $(date '+%H:%M:%S.%N')"
echo ""

for i in 0 1 2 3; do
    if [ -e /dev/video$i ]; then
        (
            v4l2-ctl -d /dev/video$i \
                --set-fmt-video=width=1920,height=1536,pixelformat=UYVY \
                --stream-mmap --stream-count=10 \
                2>&1 | tee video${i}_log.txt
        ) &
    fi
done

# 모든 캡처 완료 대기
wait

echo ""
echo "캡처 완료 시간: $(date '+%H:%M:%S.%N')"
echo ""

# 4. 타임스탬프 분석
echo ""
echo "4️⃣  타임스탬프 분석"
echo "-------------------------------------------------------------------"

for i in 0 1 2 3; do
    if [ -f "video${i}_log.txt" ]; then
        echo "Video$i 프레임 타이밍:"
        grep -E "fps:|buf" video${i}_log.txt | head -n 15
        echo ""
    fi
done

# 5. 드라이버 설정 확인
echo ""
echo "5️⃣  드라이버 트리거 설정 확인"
echo "-------------------------------------------------------------------"
echo "최근 드라이버 로그:"
dmesg | grep -i "ccg3\|mipi\|trigger\|sync" | tail -n 20
echo ""

# 6. 프레임 간격 통계
echo ""
echo "6️⃣  프레임 간격 통계 (FPS 계산)"
echo "-------------------------------------------------------------------"

for i in 0 1 2 3; do
    if [ -f "video${i}_log.txt" ]; then
        echo "Video$i:"
        
        # fps 라인 추출
        fps_info=$(grep "fps" video${i}_log.txt | tail -n 1)
        if [ -n "$fps_info" ]; then
            echo "  $fps_info"
        else
            echo "  FPS 정보 없음"
        fi
        echo ""
    fi
done

# 7. 트리거 지연 검증
echo ""
echo "7️⃣  트리거 지연 설정 검증"
echo "-------------------------------------------------------------------"
echo "pcie_init_card0.sh에서 설정된 값:"
if [ -f "$HOME/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash/pcie_init_card0.sh" ]; then
    grep -A 10 "camera_triger_delay" "$HOME/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash/pcie_init_card0.sh"
else
    echo "❌ pcie_init_card0.sh 파일을 찾을 수 없습니다."
fi
echo ""

# 8. 결론 및 권장사항
echo ""
echo "==================================================================="
echo "                         분석 결과 및 권장사항"
echo "==================================================================="
echo ""
echo "📊 측정 결과:"
echo "  • 모든 카메라가 동일한 타이밍에 프레임을 생성하면 → 동기화 OK"
echo "  • FPS가 설정값(30)과 다르면 → 설정 재확인 필요"
echo ""
echo "🔧 트러블슈팅:"
echo "  1. FPS가 낮은 경우:"
echo "     → sudo ./load_modules.sh && sudo ./pcie_init_card0.sh"
echo ""
echo "  2. 타임스탬프 차이가 큰 경우:"
echo "     → camera_triger_delay 값 조정"
echo ""
echo "  3. 하드웨어 타임스탬프 직접 확인:"
echo "     → v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=5"
echo ""
echo "💡 내부 트리거 모드 특징:"
echo "  • 모든 카메라가 Grabber 카드의 내부 클럭으로 동기화됨"
echo "  • camera_triger_delay는 각 카메라의 트리거 시점을 미세 조정"
echo "  • 설정값: Video0(0μs), Video1(500μs), Video2(1200μs), Video3(3000μs)"
echo "  • 하지만 실제 프레임 내용은 거의 동일한 시점을 캡처함"
echo ""

# 정리
cd - > /dev/null
# rm -rf "$TEMP_DIR"  # 디버깅용으로 남겨둠

echo "📁 로그 파일 위치: $TEMP_DIR"
echo ""
echo "테스트 완료!"

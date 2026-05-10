#!/bin/bash
# 카메라 포트 문제 진단 정보 수집 스크립트

OUTPUT_FILE="diagnostics_$(date +%Y%m%d_%H%M%S).txt"

echo "=== CCG3-8H 카메라 포트 진단 정보 수집 ===" | tee "$OUTPUT_FILE"
echo "수집 시간: $(date)" | tee -a "$OUTPUT_FILE"
echo "" | tee -a "$OUTPUT_FILE"

echo "=== 1. 시스템 정보 ===" | tee -a "$OUTPUT_FILE"
uname -a | tee -a "$OUTPUT_FILE"
echo "" | tee -a "$OUTPUT_FILE"

echo "=== 2. PCIe 카드 정보 ===" | tee -a "$OUTPUT_FILE"
lspci | grep -i xilinx | tee -a "$OUTPUT_FILE"
lspci -v | grep -A 10 -i xilinx | tee -a "$OUTPUT_FILE"
echo "" | tee -a "$OUTPUT_FILE"

echo "=== 3. 드라이버 정보 ===" | tee -a "$OUTPUT_FILE"
lsmod | grep xdma | tee -a "$OUTPUT_FILE"
if command -v modinfo &> /dev/null; then
    modinfo xdma 2>/dev/null | tee -a "$OUTPUT_FILE" || echo "modinfo xdma: 정보 없음" | tee -a "$OUTPUT_FILE"
fi
echo "" | tee -a "$OUTPUT_FILE"

echo "=== 4. 비디오 디바이스 목록 ===" | tee -a "$OUTPUT_FILE"
ls -l /dev/video* 2>/dev/null | tee -a "$OUTPUT_FILE" || echo "비디오 디바이스 없음" | tee -a "$OUTPUT_FILE"
echo "" | tee -a "$OUTPUT_FILE"

echo "=== 5. 비디오 디바이스 상세 정보 (포트 0~7) ===" | tee -a "$OUTPUT_FILE"
for i in {0..7}; do
    if [ -e "/dev/video$i" ]; then
        echo "--- /dev/video$i ---" | tee -a "$OUTPUT_FILE"
        if command -v v4l2-ctl &> /dev/null; then
            v4l2-ctl --device=/dev/video$i --info 2>&1 | head -10 | tee -a "$OUTPUT_FILE" || echo "v4l2-ctl 오류" | tee -a "$OUTPUT_FILE"
        else
            echo "v4l2-ctl 설치 필요 (sudo apt install v4l-utils)" | tee -a "$OUTPUT_FILE"
        fi
        echo "" | tee -a "$OUTPUT_FILE"
    else
        echo "/dev/video$i: 디바이스 없음" | tee -a "$OUTPUT_FILE"
        echo "" | tee -a "$OUTPUT_FILE"
    fi
done

echo "=== 6. 커널 메시지 (최근 200줄) ===" | tee -a "$OUTPUT_FILE"
dmesg | tail -200 | tee -a "$OUTPUT_FILE"
echo "" | tee -a "$OUTPUT_FILE"

echo "=== 7. 카메라/비디오 관련 커널 메시지 ===" | tee -a "$OUTPUT_FILE"
dmesg | grep -i "video\|camera\|serdes\|xdma" | tail -50 | tee -a "$OUTPUT_FILE"
echo "" | tee -a "$OUTPUT_FILE"

echo "=== 8. 초기화 로그 (init_card.log) ===" | tee -a "$OUTPUT_FILE"
if [ -f "init_card.log" ]; then
    cat init_card.log | tee -a "$OUTPUT_FILE"
else
    echo "init_card.log 파일 없음 (pcie_init_card0.sh 실행 필요)" | tee -a "$OUTPUT_FILE"
fi
echo "" | tee -a "$OUTPUT_FILE"

echo "=== 9. 스크립트 설정 확인 ===" | tee -a "$OUTPUT_FILE"
if [ -f "pcie_init_card0.sh" ]; then
    echo "--- 포트 4~7번 해상도 설정 ---" | tee -a "$OUTPUT_FILE"
    grep "camera_resolution [4-7]" pcie_init_card0.sh | tee -a "$OUTPUT_FILE"
    echo "" | tee -a "$OUTPUT_FILE"
    echo "--- 포트 4~7번 Serdes 타입 설정 ---" | tee -a "$OUTPUT_FILE"
    grep "camera_serdes_type\[[4-7]\]" pcie_init_card0.sh | tee -a "$OUTPUT_FILE"
else
    echo "pcie_init_card0.sh 파일 없음" | tee -a "$OUTPUT_FILE"
fi
echo "" | tee -a "$OUTPUT_FILE"

echo "=== 10. 프로세스 정보 ===" | tee -a "$OUTPUT_FILE"
ps aux | grep -E "video|xdma|camera" | grep -v grep | tee -a "$OUTPUT_FILE"
echo "" | tee -a "$OUTPUT_FILE"

echo "=== 진단 정보 수집 완료 ===" | tee -a "$OUTPUT_FILE"
echo "파일 저장 위치: $OUTPUT_FILE" | tee -a "$OUTPUT_FILE"
echo ""
echo "✅ 진단 정보가 '$OUTPUT_FILE'에 저장되었습니다."
echo "   이 파일을 업체에 전달하시면 됩니다."







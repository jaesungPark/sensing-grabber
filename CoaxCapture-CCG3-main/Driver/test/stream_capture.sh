#!/bin/bash

# 4채널 V4L2 스트리밍 데이터 수집 스크립트
# 각 카메라의 타임스탬프를 로그 파일에 저장

echo "Starting 4-channel V4L2 streaming capture..."
echo "Stream count: 100 frames per camera"
echo "Output files: cam0.log, cam1.log, cam2.log, cam3.log"
echo ""

# 4개 카메라 동시에 백그라운드로 실행
v4l2-ctl -d /dev/video0 --stream-mmap --stream-count=100 --verbose 2>&1 | tee cam0.log &
v4l2-ctl -d /dev/video1 --stream-mmap --stream-count=100 --verbose 2>&1 | tee cam1.log &
v4l2-ctl -d /dev/video2 --stream-mmap --stream-count=100 --verbose 2>&1 | tee cam2.log &
v4l2-ctl -d /dev/video3 --stream-mmap --stream-count=100 --verbose 2>&1 | tee cam3.log &

# 모든 프로세스가 완료될 때까지 대기
echo "Waiting for all processes to complete..."
wait

echo ""
echo "All streaming completed!"
echo "Log files created:"
ls -la cam*.log

# 타임스탬프 분석 예시 출력
echo ""
echo "=== Timestamp Analysis Example ==="
echo "To extract timestamps from logs:"
echo "grep 'cap dqbuf:' cam0.log | head -5"
echo "grep 'cap dqbuf:' cam1.log | head -5"
echo ""
echo "To calculate differences:"
echo "Example: cam1_ts - cam0_ts = delay in microseconds"

# 4채널 타임스탬프 비교 분석
echo ""
echo "=== 4-Channel Timestamp Analysis ==="

# 각 카메라의 첫 10개 타임스탬프 추출
echo "Extracting timestamps from all cameras..."
grep 'cap dqbuf:' cam0.log | head -10 > cam0_ts.txt
grep 'cap dqbuf:' cam1.log | head -10 > cam1_ts.txt
grep 'cap dqbuf:' cam2.log | head -10 > cam2_ts.txt
grep 'cap dqbuf:' cam3.log | head -10 > cam3_ts.txt

# 타임스탬프 파싱 함수
parse_timestamp() {
    local line="$1"
    echo "$line" | sed 's/.*ts: \([0-9]*\)\.\([0-9]*\) .*/\1\2/'
}

# pcie_init_card0.sh camera_triger_delay: 트리거 기준 절대 지연(µs). 20fps → 주기 50000µs (=360°)
CAM0_US=2083
CAM1_US=22917
CAM2_US=27083
CAM3_US=47917
PERIOD_US=50000
EXP_REL01_US=$((CAM1_US - CAM0_US))
EXP_REL02_US=$((CAM2_US - CAM0_US))
EXP_REL03_US=$((CAM3_US - CAM0_US))

unwrap_rel_us() {
    local d_us="$1"
    if (( d_us < 0 )); then
        echo $((d_us + PERIOD_US))
    else
        echo "$d_us"
    fi
}

# CamX-Cam0 = (camX_ts - cam0_ts); 2083µs 추가 보정 없음. Cam3 음수면 한 주기 언랩.
echo ""
echo "Frame-by-frame timestamp comparison (first 5 frames):"
echo "Expected CamX-Cam0 (µs): ${EXP_REL01_US}, ${EXP_REL02_US}, ${EXP_REL03_US} (Cam3 raw<0 → +${PERIOD_US}µs)."
echo "Frame | Cam0(us)        | Cam1(us)        | Cam2(us)        | Cam3(us)        | Cam1-Cam0(ms) | Cam2-Cam0(ms) | Cam3-Cam0(ms)"
echo "------|-----------------|-----------------|-----------------|-----------------|---------------|---------------|---------------"

for i in {1..5}; do
    cam0_line=$(grep "seq:      $i " cam0_ts.txt)
    cam1_line=$(grep "seq:      $i " cam1_ts.txt)
    cam2_line=$(grep "seq:      $i " cam2_ts.txt)
    cam3_line=$(grep "seq:      $i " cam3_ts.txt)
    
    if [[ -n "$cam0_line" && -n "$cam1_line" && -n "$cam2_line" && -n "$cam3_line" ]]; then
        cam0_ts=$(parse_timestamp "$cam0_line")
        cam1_ts=$(parse_timestamp "$cam1_line")
        cam2_ts=$(parse_timestamp "$cam2_line")
        cam3_ts=$(parse_timestamp "$cam3_line")
        
        d01_us=$((cam1_ts - cam0_ts))
        d02_us=$((cam2_ts - cam0_ts))
        d03_us=$((cam3_ts - cam0_ts))
        d03_u=$(unwrap_rel_us "$d03_us")
        diff01=$(echo "scale=3; $d01_us / 1000" | bc -l)
        diff02=$(echo "scale=3; $d02_us / 1000" | bc -l)
        diff03=$(echo "scale=3; $d03_u / 1000" | bc -l)
        
        printf "%-6d| %-16s | %-16s | %-16s | %-16s | %-13s | %-13s | %-13s\n" \
            "$i" "$cam0_ts" "$cam1_ts" "$cam2_ts" "$cam3_ts" "$diff01" "$diff02" "$diff03"
    fi
done

echo ""
echo "=== First Frame Delay Analysis ==="
echo "Using first dqbuf timestamp per camera (same index line across cam0..cam3 logs)."

# 모든 프레임의 타임스탬프 추출
grep 'cap dqbuf:' cam0.log | sed 's/.*ts: \([0-9]*\)\.\([0-9]*\) .*/\1\2/' > cam0_all.txt
grep 'cap dqbuf:' cam1.log | sed 's/.*ts: \([0-9]*\)\.\([0-9]*\) .*/\1\2/' > cam1_all.txt
grep 'cap dqbuf:' cam2.log | sed 's/.*ts: \([0-9]*\)\.\([0-9]*\) .*/\1\2/' > cam2_all.txt
grep 'cap dqbuf:' cam3.log | sed 's/.*ts: \([0-9]*\)\.\([0-9]*\) .*/\1\2/' > cam3_all.txt

min_frames=$(wc -l < cam0_all.txt | tr -d ' ')
if [[ -n "$min_frames" && "$min_frames" -gt 0 ]]; then
    echo "Analyzing first $min_frames frames per camera (cam0 line count)..."
    
    cam0_first=$(head -1 cam0_all.txt)
    cam1_first=$(head -1 cam1_all.txt)
    cam2_first=$(head -1 cam2_all.txt)
    cam3_first=$(head -1 cam3_all.txt)
    
    fd01_us=$((cam1_first - cam0_first))
    fd02_us=$((cam2_first - cam0_first))
    fd03_raw_us=$((cam3_first - cam0_first))
    fd03_us=$(unwrap_rel_us "$fd03_raw_us")
    first_diff01=$(echo "scale=3; $fd01_us / 1000" | bc -l)
    first_diff02=$(echo "scale=3; $fd02_us / 1000" | bc -l)
    first_diff03=$(echo "scale=3; $fd03_us / 1000" | bc -l)
    exp_rel01_ms=$(echo "scale=3; $EXP_REL01_US / 1000" | bc -l)
    exp_rel02_ms=$(echo "scale=3; $EXP_REL02_US / 1000" | bc -l)
    exp_rel03_ms=$(echo "scale=3; $EXP_REL03_US / 1000" | bc -l)
    
    echo "First frame CamX-Cam0 (V4L2 ts difference, µs → ms):"
    echo "  Cam1-Cam0: ${first_diff01} ms (raw ${fd01_us} us)"
    echo "  Cam2-Cam0: ${first_diff02} ms (raw ${fd02_us} us)"
    if (( fd03_raw_us < 0 )); then
        echo "  Cam3-Cam0: ${first_diff03} ms (raw ${fd03_raw_us} us → unwrapped +${PERIOD_US} us → ${fd03_us} us)"
    else
        echo "  Cam3-Cam0: ${first_diff03} ms (raw ${fd03_us} us)"
    fi
    
    echo ""
    echo "=== Configuration Comparison ==="
    echo "Expected (pcie_init_card0.sh), trigger-absolute: Cam0 ${CAM0_US} us, Cam1 ${CAM1_US} us, Cam2 ${CAM2_US} us, Cam3 ${CAM3_US} us"
    echo "Expected CamX-Cam0 (for log comparison): ${EXP_REL01_US} us, ${EXP_REL02_US} us, ${EXP_REL03_US} us"
    echo "Expected phase @20fps (trigger-absolute): 15° / 165° / 195° / 345°"
    echo ""
    echo "Measured first-frame CamX-Cam0 (ms):"
    echo "  Cam0: 0.000 ms (reference)"
    echo "  Cam1: ${first_diff01} ms"
    echo "  Cam2: ${first_diff02} ms"
    echo "  Cam3: ${first_diff03} ms"
    
    error01=$(echo "scale=3; $first_diff01 - $exp_rel01_ms" | bc -l)
    error02=$(echo "scale=3; $first_diff02 - $exp_rel02_ms" | bc -l)
    error03=$(echo "scale=3; $first_diff03 - $exp_rel03_ms" | bc -l)
    
    echo ""
    echo "Measurement errors (measured CamX-Cam0 minus expected CamX-Cam0):"
    echo "  Cam1: ${error01} ms"
    echo "  Cam2: ${error02} ms"
    echo "  Cam3: ${error03} ms"
    
    echo ""
    echo "=== Phase Angle Analysis ==="
    echo "Cam0-relative phase (CamX-Cam0 ms → ×360/50); expected 150° / 180° / 330° (=165−15, 195−15, 345−15):"
    angle01=$(echo "scale=1; ($first_diff01 * 360) / 50" | bc -l)
    angle02=$(echo "scale=1; ($first_diff02 * 360) / 50" | bc -l)
    angle03=$(echo "scale=1; ($first_diff03 * 360) / 50" | bc -l)
    echo "  Cam0:  0° (reference; absolute setup 15°)"
    echo "  Cam1: ${angle01}° (expected Cam0-relative: 150°)"
    echo "  Cam2: ${angle02}° (expected Cam0-relative: 180°)"
    echo "  Cam3: ${angle03}° (expected Cam0-relative: 330°)"
    
    angle_error01=$(echo "scale=1; $angle01 - 150" | bc -l)
    angle_error02=$(echo "scale=1; $angle02 - 180" | bc -l)
    angle_error03=$(echo "scale=1; $angle03 - 330" | bc -l)
    
    echo ""
    echo "Phase angle errors (Cam0-relative):"
    echo "  Cam1: ${angle_error01}°"
    echo "  Cam2: ${angle_error02}°"
    echo "  Cam3: ${angle_error03}°"
fi

# 임시 파일 정리
rm -f cam0_ts.txt cam1_ts.txt cam2_ts.txt cam3_ts.txt
rm -f cam0_all.txt cam1_all.txt cam2_all.txt cam3_all.txt

echo ""
echo "Analysis completed!"

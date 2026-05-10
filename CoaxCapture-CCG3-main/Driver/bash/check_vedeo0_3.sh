#!/bin/bash
# video0~3 v4l2 타임스탬프·FPS 확인 스크립트
# 사용법: ./check_video0_3.sh [프레임수]
# 예: ./check_video0_3.sh 10

set -e
COUNT="${1:-10}"
OUT_DIR="${OUT_DIR:-./video_check_logs}"
mkdir -p "$OUT_DIR"
LOG_PREFIX="$OUT_DIR/$(date +%Y%m%d_%H%M%S)"

echo "=== video0~3 스트림 확인 (프레임 수: $COUNT) ==="
echo "로그 디렉터리: $OUT_DIR"
echo ""

for i in 0 1 2 3; do
    dev="/dev/video$i"
    if [ ! -e "$dev" ]; then
        echo "[video$i] $dev 없음 - 건너뜀"
        continue
    fi
    echo "--- $dev ---"
    log="${LOG_PREFIX}_video${i}.txt"
    if v4l2-ctl --stream-mmap --stream-count="$COUNT" -d "$dev" --verbose 2>&1 | tee "$log" | grep -E "dqbuf|fps:|delta:"
    then
        echo "  로그: $log"
    else
        echo "  (출력 없음 또는 오류) 로그: $log"
    fi
    echo ""
done

echo "=== 요약 (ts/delta/fps) ==="
for i in 0 1 2 3; do
    log="${LOG_PREFIX}_video${i}.txt"
    [ -f "$log" ] || continue
    echo "[video$i]"
    grep -E "delta:|fps:" "$log" | tail -5
    echo ""
done
echo "완료. 상세 로그: $LOG_PREFIX"_video*.txt
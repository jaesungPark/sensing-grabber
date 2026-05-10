#!/usr/bin/env bash
# delay_verify_4ch 저장 Raw를 프레임 번호·cam 번호만으로 ffplay 재생
# Usage:
#   ./view_delay_raw.sh <base_dir|run_dir> <frame> <cam> [width height [pixel_format]]
# 예:
#   ./view_delay_raw.sh /tmp/cap1 4 0
#   ./view_delay_raw.sh /tmp/cap1/run_20250326_153045_12345 4 0 1920 1536 uyvy422

set -euo pipefail

BASE_OR_RUN="${1:?base 또는 run_* 디렉터리}"
FRAME="${2:?프레임 번호 (정수, 예: 4 → f00004)}"
CAM="${3:?cam 번호 0~3}"
W="${4:-}"
H="${5:-}"
PIX="${6:-}"

pick_run_dir() {
    local b="$1"
    if compgen -G "$b/run_"* >/dev/null 2>&1; then
        ls -td "$b"/run_* 2>/dev/null | head -1
    else
        echo "$b"
    fi
}

RUN="$(pick_run_dir "$BASE_OR_RUN")"
if [[ ! -d "$RUN" ]]; then
    echo "디렉터리 없음: $RUN" >&2
    exit 1
fi

if [[ -f "$RUN/format.txt" ]]; then
    [[ -z "$W" ]] && W="$(grep -E '^width=' "$RUN/format.txt" | head -1 | cut -d= -f2)"
    [[ -z "$H" ]] && H="$(grep -E '^height=' "$RUN/format.txt" | head -1 | cut -d= -f2)"
    if [[ -z "$PIX" ]]; then
        fc="$(grep -E '^pixelformat=' "$RUN/format.txt" | head -1 | cut -d= -f2 | cut -d' ' -f1)"
        case "$fc" in
            UYVY|uyvy) PIX=uyvy422 ;;
            YUYV|yuyv) PIX=yuyv422 ;;
            *) PIX=uyvy422 ;;
        esac
    fi
fi

[[ -n "$W" && -n "$H" ]] || {
    echo "width/height 필요: format.txt 없거나 비어 있음. 수동: $0 ... $FRAME $CAM 1920 1536 uyvy422" >&2
    exit 1
}
[[ -n "$PIX" ]] || PIX=uyvy422

shopt -s nullglob
PAT="$RUN/f$(printf '%05d' "$FRAME")_cam${CAM}_"*.raw
FILES=( $PAT )
shopt -u nullglob

if [[ ${#FILES[@]} -eq 0 ]]; then
    echo "파일 없음: $PAT" >&2
    exit 1
fi
if [[ ${#FILES[@]} -gt 1 ]]; then
    echo "경고: 패턴에 파일이 ${#FILES[@]}개 — 첫 번째만 재생" >&2
fi

echo "file: ${FILES[0]}" >&2
echo "video_size ${W}x${H} pixel_format $PIX" >&2
exec ffplay -f rawvideo -pixel_format "$PIX" -video_size "${W}x${H}" -i "${FILES[0]}"

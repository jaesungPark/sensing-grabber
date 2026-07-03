#!/usr/bin/env bash
# WBS §2 NO4: fusion bag + lidar→camera PNG (extrinsic tune loop helper)
#
# 사전: A+B+F, extrinsics.yaml·camera calib 반영 후
#
#   BAG=~/bags/fusion_full_xxx FULL_PAYLOAD=1 dev/tsync-lab/scripts/record_fusion_bag.sh
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/run_wbs_s2_projection_gate.sh
#
# 환경: BAG, EXTRINSICS, CALIB, MAX_FRAMES, TUNE_ITER (1..5)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PROJECT="${ROOT}/tsync-lab/scripts/project_lidar_to_image.py"
RECORD="${ROOT}/tsync-lab/scripts/record_fusion_bag.sh"
REPORT_DIR="${REPORT_DIR:-${ROOT}/../docs/reports}"
EXTRINSICS="${EXTRINSICS:-${ROOT}/../ros2-4cam/config/extrinsics.yaml}"
CALIB="${CALIB:-${ROOT}/../ros2-4cam/config/camera0_calibration.yaml}"
MAX_FRAMES="${MAX_FRAMES:-30}"
MIN_PNG="${MIN_PNG:-3}"
TUNE_ITER="${TUNE_ITER:-1}"
OUT_DIR="${REPORT_DIR}/projection_tune_${TUNE_ITER}"
CLEAR_OUT="${CLEAR_OUT:-0}"
mkdir -p "${REPORT_DIR}" "${OUT_DIR}"

export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-0}"

_resolve_bag() {
  local candidate="${1:-}"
  candidate="${candidate/#\~/$HOME}"
  if [[ -z "${candidate}" ]]; then
    return 1
  fi
  if [[ "${candidate}" == *YYYYMMDD* ]]; then
    echo "ERROR: BAG looks like a placeholder (${candidate}). Use real path or omit BAG." >&2
    return 1
  fi
  if [[ ! -d "${candidate}" ]]; then
    echo "ERROR: bag directory not found: ${candidate}" >&2
    return 1
  fi
  if ! compgen -G "${candidate}/*.db3" >/dev/null 2>&1; then
    echo "ERROR: no .db3 in bag: ${candidate}" >&2
    return 1
  fi
  BAG="${candidate}"
  return 0
}

if [[ -z "${BAG:-}" ]]; then
  if [[ -f /tmp/fusion_bag_last_path.txt ]]; then
    BAG="$(cat /tmp/fusion_bag_last_path.txt)"
    BAG="${BAG/#\~/$HOME}"
  elif [[ "${SELF_TEST:-0}" == "1" ]]; then
    echo "No BAG — projection self_test mode" >&2
    python3 "${PROJECT}" --self-test \
      --extrinsics "${EXTRINSICS}" \
      --calib "${CALIB}" \
      --out-dir "${OUT_DIR}"
    BAG=""
  else
    echo "ERROR: set BAG=~/bags/... or run record_fusion_bag.sh first (writes /tmp/fusion_bag_last_path.txt)" >&2
    echo "       or SELF_TEST=1 for synthetic PNG only" >&2
    exit 1
  fi
fi

if [[ -n "${BAG:-}" ]]; then
  _resolve_bag "${BAG}" || exit 1
fi

if [[ -n "${BAG:-}" ]]; then
  if [[ "${CLEAR_OUT}" == "1" ]]; then
    rm -f "${OUT_DIR}"/frame_*.png "${OUT_DIR}/projection_meta.json"
  fi
  echo "=== WBS §2 NO4 projection gate (iter=${TUNE_ITER}) ==="
  echo "bag=${BAG} out=${OUT_DIR}"

  python3 "${PROJECT}" \
    --bag "${BAG}" \
    --extrinsics "${EXTRINSICS}" \
    --calib "${CALIB}" \
    --camera-topic /camera0/image_raw \
    --lidar-topic /rslidar_points \
    --max-frames "${MAX_FRAMES}" \
    --out-dir "${OUT_DIR}" \
    --png-every 5
fi

GATE_JSON="${REPORT_DIR}/s2_projection_gate.json"
GATE_TXT="${REPORT_DIR}/s2_projection_gate.txt"

python3 - "${OUT_DIR}" "${GATE_JSON}" "${GATE_TXT}" "${MIN_PNG}" "${TUNE_ITER}" "${BAG}" "${EXTRINSICS}" <<'PY'
import json, sys
from pathlib import Path

out_dir = Path(sys.argv[1])
out_json = Path(sys.argv[2])
out_txt = Path(sys.argv[3])
min_png = int(sys.argv[4])
tune_iter = int(sys.argv[5])
bag = sys.argv[6]
extrinsics = sys.argv[7]

pngs = sorted(out_dir.glob("frame_*.png"))
meta_path = out_dir / "projection_meta.json"
meta = json.loads(meta_path.read_text()) if meta_path.is_file() else {}

result = {
    "bag": bag,
    "extrinsics": extrinsics,
    "out_dir": str(out_dir),
    "tune_iter": tune_iter,
    "n_png": len(pngs),
    "min_png": min_png,
    "frames_projected": meta.get("frames_projected"),
    "skip_ratio": meta.get("skip_ratio"),
    "pass_png_count": len(pngs) >= min_png,
    "pass_bag": bool(bag) and Path(bag).is_dir(),
    "pass": len(pngs) >= min_png and bool(bag) and Path(bag).is_dir(),
}
out_json.write_text(json.dumps(result, indent=2) + "\n")
lines = [
    f"bag={bag}",
    f"extrinsics={extrinsics}",
    f"tune_iter={tune_iter}",
    f"png_count={len(pngs)} (min={min_png})",
    f"PASS={'YES' if result['pass'] else 'NO'}",
]
out_txt.write_text("\n".join(lines) + "\n")
print("\n".join(lines))
sys.exit(0 if result["pass"] else 1)
PY
_py_exit=$?
echo "Wrote ${GATE_JSON}"
exit "${_py_exit}"

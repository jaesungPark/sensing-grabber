#!/usr/bin/env bash
# WBS §1 NO3: GPS stamp bag + cam/lidar↔gps nearest p50 (Pass: < 50 ms)
#
# 사전: A+B+F(gps_source:=serial) 실행, /gps/fix Hz > 0
#
#   export ROS_DOMAIN_ID=0
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/run_wbs_s1_gps_stamp_gate.sh
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
RECORD="${ROOT}/tsync-lab/scripts/record_stamp_only_bag.sh"
ANALYZE="${ROOT}/tsync-lab/scripts/bag_header_stamp_sync.py"
REPORT_DIR="${REPORT_DIR:-${ROOT}/../docs/reports}"
mkdir -p "${REPORT_DIR}"

export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-0}"
export RECORD_GPS=1
export DURATION_SEC="${DURATION_SEC:-45}"
GPS_P50_LIMIT_MS="${GPS_P50_LIMIT_MS:-50}"

TS="$(date +%Y%m%d_%H%M%S)"
BAG_ROOT="${BAG_ROOT:-$HOME/bags/wbs_gps_stamp_${TS}}"

echo "=== WBS §1 NO3 GPS stamp gate ==="

if [[ -n "${BAG:-}" ]]; then
  ACTUAL_BAG="${BAG}"
  echo "Using existing bag: ${ACTUAL_BAG}"
elif [[ "${USE_FIXTURE:-0}" == "1" ]]; then
  FIXTURE="${REPORT_DIR}/wbs_gps_stamp_fixture_$(date +%Y%m%d_%H%M%S)"
  python3 "${ROOT}/tsync-lab/scripts/create_wbs_gps_stamp_fixture_bag.py" --out "${FIXTURE}"
  ACTUAL_BAG="${FIXTURE}"
else
  if ! ros2 topic list 2>/dev/null | grep -qx '/gps/fix'; then
    echo "FAIL: /gps/fix 없음 — F(gps_source:=serial) 기동 또는 BAG=/path USE_FIXTURE=1" >&2
    exit 1
  fi

  chmod +x "${RECORD}" 2>/dev/null || true
  CAM_IN_TOPIC="${CAM_IN_TOPIC:-/camera0/image_raw}" \
    DURATION_SEC="${DURATION_SEC}" \
    RECORD_GPS=1 \
    "${RECORD}" "${BAG_ROOT}"

  ACTUAL_BAG="$(cat /tmp/stamp_only_bag_last_path.txt)"
fi
SUMMARY_JSON="${REPORT_DIR}/s1_gps_stamp_summary.json"
GATE_JSON="${REPORT_DIR}/s1_gps_stamp_gate.json"
GATE_TXT="${REPORT_DIR}/s1_gps_stamp_gate.txt"

python3 "${ANALYZE}" \
  --bag "${ACTUAL_BAG}" \
  --camera /sync_stamp/camera \
  --lidar /sync_stamp/lidar \
  --gps /gps/fix \
  --mode both \
  --storage sqlite3 \
  --json-summary-out "${SUMMARY_JSON}"

python3 - "${SUMMARY_JSON}" "${GATE_JSON}" "${GATE_TXT}" "${GPS_P50_LIMIT_MS}" "${ACTUAL_BAG}" <<'PY'
import json, sys
from pathlib import Path

summary = json.loads(Path(sys.argv[1]).read_text())
out_json = Path(sys.argv[2])
out_txt = Path(sys.argv[3])
limit = float(sys.argv[4])
bag = sys.argv[5]

gps_cam = summary.get("gps_cam_nearest_delta_ms") or {}
gps_lid = summary.get("gps_lid_nearest_delta_ms") or {}
cam_p50 = gps_cam.get("p50_ms")
lid_p50 = gps_lid.get("p50_ms")
cam_n = gps_cam.get("n")
lid_n = gps_lid.get("n")

def ok(v):
    return v is not None and abs(float(v)) < limit

pass_cam = ok(cam_p50)
pass_lid = ok(lid_p50)
result = {
    "bag": bag,
    "camera_gps_p50_ms": cam_p50,
    "lidar_gps_p50_ms": lid_p50,
    "n_camera_gps_pairs": cam_n,
    "n_lidar_gps_pairs": lid_n,
    "limit_ms": limit,
    "fixture": "wbs_gps_stamp_fixture" in bag,
    "pass": pass_cam and pass_lid,
}
out_json.write_text(json.dumps(result, indent=2) + "\n")
lines = [
    f"bag={bag}",
    f"camera↔gps nearest p50_ms={cam_p50} (n={cam_n})",
    f"lidar↔gps nearest p50_ms={lid_p50} (n={lid_n})",
    f"PASS={'YES' if result['pass'] else 'NO'} (both |p50|<{limit} ms)",
]
out_txt.write_text("\n".join(lines) + "\n")
print("\n".join(lines))
sys.exit(0 if result["pass"] else 1)
PY

echo "Wrote ${GATE_JSON}"

#!/usr/bin/env bash
# WBS §1 NO2: CAM–Lidar baseline 3회 + 집계 (Pass: nearest p50 ±5 ms, stdev 안정)
#
# 사전: 터미널 A(cam), B(lidar) 실행. stamp 보정 노드 OFF.
#
#   export ROS_DOMAIN_ID=0
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/run_wbs_s1_baseline_gate.sh
#   RUNS=10 … (통계 확장 시 덮어쓰기)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BASELINE="${ROOT}/tsync-lab/scripts/run_baseline_repeat.sh"
REPORT_DIR="${REPORT_DIR:-${ROOT}/../docs/reports}"
mkdir -p "${REPORT_DIR}"

export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-0}"
export RUNS="${RUNS:-3}"
export INTERVAL_SEC="${INTERVAL_SEC:-15}"
export DURATION_SEC="${DURATION_SEC:-30}"

echo "=== WBS §1 NO2 baseline gate (RUNS=${RUNS}) ==="
echo "hostname=$(hostname)  ROS_DOMAIN_ID=${ROS_DOMAIN_ID}"

if ! ros2 topic list 2>/dev/null | grep -qx '/camera0/image_raw'; then
  echo "FAIL: /camera0/image_raw 없음 — 터미널 A 기동" >&2
  exit 1
fi
if ! ros2 topic list 2>/dev/null | grep -qx '/rslidar_points'; then
  echo "FAIL: /rslidar_points 없음 — 터미널 B 기동" >&2
  exit 1
fi

chmod +x "${BASELINE}" 2>/dev/null || true
"${BASELINE}"

CAL_ROOT="$(cat /tmp/baseline_repeat_last_path.txt)"
GATE_JSON="${REPORT_DIR}/s1_baseline_gate.json"
GATE_TXT="${REPORT_DIR}/s1_baseline_gate.txt"

python3 - "${CAL_ROOT}" "${GATE_JSON}" "${GATE_TXT}" <<'PY'
import json, statistics, sys
from pathlib import Path

cal = Path(sys.argv[1])
out_json = Path(sys.argv[2])
out_txt = Path(sys.argv[3])
P50_LIMIT_MS = 5.0
STDEV_LIMIT_MS = 5.0

rows = []
for p in sorted(cal.glob("run_*_summary.json")):
    d = json.loads(p.read_text())
    nd = d.get("nearest_delta_ms") or {}
    cs = d.get("camera_stamp_dup") or {}
    dup_raw = cs.get("duplicate_ratio")
    dup = float(dup_raw if dup_raw is not None else 1.0)
    p50 = nd.get("p50_ms")
    if p50 is None or dup > 0.01:
        continue
    rows.append(float(p50))

result = {
    "cal_root": str(cal),
    "valid_runs": len(rows),
    "total_runs": len(list(cal.glob("run_*_summary.json"))),
    "p50_median_ms": statistics.median(rows) if rows else None,
    "p50_stdev_ms": statistics.stdev(rows) if len(rows) > 1 else 0.0,
    "p50_min_ms": min(rows) if rows else None,
    "p50_max_ms": max(rows) if rows else None,
    "pass_p50_abs_le_ms": P50_LIMIT_MS,
    "pass_stdev_le_ms": STDEV_LIMIT_MS,
}
if rows:
    med = result["p50_median_ms"]
    st = result["p50_stdev_ms"]
    result["pass"] = abs(med) <= P50_LIMIT_MS and st <= STDEV_LIMIT_MS
else:
    result["pass"] = False

out_json.write_text(json.dumps(result, indent=2) + "\n")
lines = [
    f"CAL_ROOT={cal}",
    f"valid_runs={result['valid_runs']}/{result['total_runs']}",
    f"p50_median_ms={result['p50_median_ms']}",
    f"p50_stdev_ms={result['p50_stdev_ms']}",
    f"PASS={'YES' if result['pass'] else 'NO'} (|p50|<={P50_LIMIT_MS} ms, stdev<={STDEV_LIMIT_MS} ms)",
]
out_txt.write_text("\n".join(lines) + "\n")
print("\n".join(lines))
sys.exit(0 if result["pass"] else 1)
PY

echo "Wrote ${GATE_JSON}"
echo "Next: generate_temporal_sync_report.py or run_wbs_gates.sh"

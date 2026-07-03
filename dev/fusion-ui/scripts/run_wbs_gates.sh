#!/usr/bin/env bash
# WBS §1·§2 gate runner — baseline, GPS stamp, spatial checks, temporal report
#
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/run_wbs_gates.sh [--s1-only|--s2-only|--s3-week1]
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
SCRIPTS="${ROOT}/fusion-ui/scripts"
REPORT_DIR="${REPORT_DIR:-${ROOT}/../docs/reports}"
mkdir -p "${REPORT_DIR}"

MODE="${1:-all}"
export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-0}"

run() {
  local name="$1"; shift
  echo ""
  echo "######## ${name} ########"
  if "$@"; then
    echo ">>> ${name}: OK"
    return 0
  else
    echo ">>> ${name}: FAIL (continuing)"
    return 1
  fi
}

fail=0

if [[ "${MODE}" == "all" || "${MODE}" == "--s1-only" ]]; then
  run "§1 NO2 baseline" bash "${SCRIPTS}/run_wbs_s1_baseline_gate.sh" || fail=$((fail+1))
  run "§1 NO3 GPS stamp" bash "${SCRIPTS}/run_wbs_s1_gps_stamp_gate.sh" || fail=$((fail+1))
  run "§1 report" python3 "${ROOT}/tsync-lab/scripts/generate_temporal_sync_report.py" \
    --report-dir "${REPORT_DIR}" || fail=$((fail+1))
fi

if [[ "${MODE}" == "all" || "${MODE}" == "--s2-only" ]]; then
  run "§2 NO1 extrinsics TF" bash "${SCRIPTS}/check_extrinsics_tf.sh" || fail=$((fail+1))
  run "§2 NO2 camera_info" bash "${SCRIPTS}/check_camera_info.sh" || fail=$((fail+1))
  run "§2 NO3 gps map" bash "${SCRIPTS}/check_spatial_gps_map.sh" || fail=$((fail+1))
  run "§2 spatial report" python3 "${ROOT}/tsync-lab/scripts/generate_spatial_sync_report.py" \
    --report-dir "${REPORT_DIR}" || fail=$((fail+1))
  run "§2 NO4 projection" bash "${SCRIPTS}/run_wbs_s2_projection_gate.sh" || fail=$((fail+1))
fi

if [[ "${MODE}" == "all" || "${MODE}" == "--s3-week1" ]]; then
  run "§3 week1 smoke" bash "${SCRIPTS}/run_wbs_s3_week1_smoke.sh" || fail=$((fail+1))
fi

echo ""
echo "Report dir: ${REPORT_DIR}"
ls -la "${REPORT_DIR}" 2>/dev/null || true
exit "${fail}"

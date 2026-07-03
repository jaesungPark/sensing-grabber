#!/usr/bin/env bash
# WBS §3 1주차 smoke — verify + sync_status + Web API
#
# 사전: A+B+F + fusion_sync_monitor + (선택) FUSION_MODE=1 web_dashboard
#
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/run_wbs_s3_week1_smoke.sh
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
REPORT_DIR="${REPORT_DIR:-${ROOT}/../docs/reports}"
VERIFY="${ROOT}/fusion-ui/scripts/verify_fusion_topics.sh"
GATE_JSON="${REPORT_DIR}/s3_week1_gate.json"
GATE_TXT="${REPORT_DIR}/s3_week1_gate.txt"
WEB_PORT="${WEB_PORT:-8080}"
WEB_HOST="${WEB_HOST:-127.0.0.1}"
SAMPLES="${SAMPLES:-3}"

mkdir -p "${REPORT_DIR}"
export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-0}"

set +u
# shellcheck source=/dev/null
source "${ROOT}/tsync-lab/scripts/source_fusion_ws.bash" 2>/dev/null || true
set -u

pass_verify=0
pass_sync_topic=0
pass_web_api=0
verify_note=""
sync_note=""
web_note=""
sync_samples='{"samples":[],"sync_ok_count":0,"n":0}'

echo "=== WBS §3 week1 smoke ==="

if [[ -x "${VERIFY}" ]]; then
  if NUM_CAMERAS=1 CHECK_GPS="${CHECK_GPS:-0}" "${VERIFY}" 8; then
    pass_verify=1
    verify_note="verify_fusion_topics PASS"
  else
    verify_note="verify_fusion_topics FAIL (A+B+F 기동 확인)"
  fi
else
  verify_note="verify script missing"
fi

if command -v ros2 >/dev/null 2>&1; then
  if ros2 topic list 2>/dev/null | grep -qx "/fusion/sync_status"; then
    python3 - "${SAMPLES}" <<'PY' | tee /tmp/s3_sync_samples.json
import json, subprocess, sys

n = int(sys.argv[1])
rows = []
ok_count = 0
for i in range(n):
    try:
        out = subprocess.run(
            ["ros2", "topic", "echo", "/fusion/sync_status", "--once"],
            capture_output=True, text=True, timeout=25,
        )
    except (subprocess.TimeoutExpired, FileNotFoundError):
        rows.append({"sample": i + 1, "error": "timeout"})
        continue
    if out.returncode != 0:
        rows.append({"sample": i + 1, "error": "echo failed"})
        continue
    text = out.stdout
    def grab(key):
        for line in text.splitlines():
            if line.strip().startswith(key + ":"):
                return line.split(":", 1)[1].strip()
        return None
    row = {
        "sample": i + 1,
        "camera_hz": grab("camera_hz"),
        "lidar_hz": grab("lidar_hz"),
        "cam_lidar_delta_ms": grab("cam_lidar_delta_ms"),
        "sync_ok": grab("sync_ok"),
        "camera_ok": grab("camera_ok"),
        "lidar_ok": grab("lidar_ok"),
    }
    if row.get("sync_ok") == "true":
        ok_count += 1
    rows.append(row)
print(json.dumps({"samples": rows, "sync_ok_count": ok_count, "n": n}))
PY
    sync_samples="$(cat /tmp/s3_sync_samples.json)"
    ok_n="$(python3 -c "import json; d=json.load(open('/tmp/s3_sync_samples.json')); print(d.get('sync_ok_count',0))")"
    if [[ "${ok_n:-0}" -ge 1 ]]; then
      pass_sync_topic=1
      sync_note="sync_status samples sync_ok>=1"
    else
      sync_note="sync_status published but sync_ok false or echo timeout"
    fi
  else
    sync_note="/fusion/sync_status not found (launch fusion_sync_monitor)"
  fi
else
  sync_note="ros2 not available"
fi

# echo timeout 완화: topic 존재 + Web API sync_ok true 이면 Pass
api_out=""
if command -v curl >/dev/null 2>&1; then
  api_out="$(curl -sf --max-time 3 "http://${WEB_HOST}:${WEB_PORT}/api/sync_status" 2>/dev/null)" || true
fi

if [[ "${pass_sync_topic}" -eq 0 && -n "${api_out}" ]]; then
  if echo "${api_out}" | python3 -c "import json,sys; d=json.load(sys.stdin); sys.exit(0 if d.get('sync_ok') else 1)" 2>/dev/null; then
    pass_sync_topic=1
    sync_note="sync_ok via /api/sync_status (echo fallback)"
  fi
fi

if [[ -n "${api_out}" ]]; then
  if echo "${api_out}" | python3 -c "import json,sys; d=json.load(sys.stdin); sys.exit(0 if d.get('available') else 1)" 2>/dev/null; then
    pass_web_api=1
    web_note="GET /api/sync_status available=true"
  else
    web_note="API reachable but available=false (monitor/web not synced)"
  fi
elif command -v curl >/dev/null 2>&1; then
  web_note="Web API unreachable (FUSION_MODE=1 app.py on port ${WEB_PORT}?)"
else
  web_note="curl not available"
fi

pass_all=0
if [[ "${pass_verify}" -eq 1 && "${pass_sync_topic}" -eq 1 && "${pass_web_api}" -eq 1 ]]; then
  pass_all=1
fi

python3 - "${GATE_JSON}" "${GATE_TXT}" "${pass_verify}" "${pass_sync_topic}" "${pass_web_api}" "${pass_all}" \
  "${verify_note}" "${sync_note}" "${web_note}" "${sync_samples}" <<'PY'
import json, sys
from pathlib import Path

out_json = Path(sys.argv[1])
out_txt = Path(sys.argv[2])
pv, ps, pw, pa = (int(sys.argv[i]) for i in range(3, 7))
verify_note, sync_note, web_note = sys.argv[7], sys.argv[8], sys.argv[9]
sync_extra = json.loads(sys.argv[10]) if sys.argv[10].strip() else {}
if not isinstance(sync_extra, dict):
    sync_extra = {"samples": sync_extra}

result = {
    "wbs": "section3_week1",
    "pass_verify_topics": bool(pv),
    "pass_sync_status": bool(ps),
    "pass_web_api": bool(pw),
    "pass": bool(pa),
    "verify_note": verify_note,
    "sync_note": sync_note,
    "web_note": web_note,
}
result.update(sync_extra)
out_json.write_text(json.dumps(result, indent=2) + "\n")
lines = [
    f"PASS={'YES' if result['pass'] else 'NO'}",
    f"  verify_topics={'YES' if pv else 'NO'} — {verify_note}",
    f"  sync_status={'YES' if ps else 'NO'} — {sync_note}",
    f"  web_api={'YES' if pw else 'NO'} — {web_note}",
]
out_txt.write_text("\n".join(lines) + "\n")
print("\n".join(lines))
print(f"Wrote {out_json}")
PY

exit $((1 - pass_all))

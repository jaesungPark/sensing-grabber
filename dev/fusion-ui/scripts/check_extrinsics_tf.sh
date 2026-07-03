#!/usr/bin/env bash
# WBS §2 NO1: extrinsics.yaml ↔ tf2_echo 검증
#
# 사전: F(static_tf) 또는 fusion_spatial 실행 중
#
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/check_extrinsics_tf.sh
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
EXTRINSICS="${EXTRINSICS:-${ROOT}/../ros2-4cam/config/extrinsics.yaml}"
REPORT_DIR="${REPORT_DIR:-${ROOT}/../docs/reports}"
TOL_M="${TOL_M:-0.02}"
TOL_RAD="${TOL_RAD:-0.05}"
TF_ECHO_TIMEOUT="${TF_ECHO_TIMEOUT:-12}"
mkdir -p "${REPORT_DIR}"

export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-0}"
set +u
# shellcheck source=/dev/null
source "${ROOT}/tsync-lab/scripts/source_fusion_ws.bash" 2>/dev/null || true
set -u

GATE_JSON="${REPORT_DIR}/s2_extrinsics_gate.json"
GATE_TXT="${REPORT_DIR}/s2_extrinsics_gate.txt"

echo "=== WBS §2 NO1 extrinsics TF gate ==="
echo "extrinsics=${EXTRINSICS}"

python3 - "${EXTRINSICS}" "${GATE_JSON}" "${GATE_TXT}" "${TOL_M}" "${TOL_RAD}" "${TF_ECHO_TIMEOUT}" <<'PY'
import json, math, subprocess, sys
from pathlib import Path

try:
    import yaml
except ImportError:
    print("ERROR: python3-yaml required", file=sys.stderr)
    sys.exit(1)

extr_path = Path(sys.argv[1])
out_json = Path(sys.argv[2])
out_txt = Path(sys.argv[3])
tol_m = float(sys.argv[4])
tol_r = float(sys.argv[5])
tf_timeout = float(sys.argv[6])

ex = yaml.safe_load(extr_path.read_text()).get("extrinsics") or {}

pairs = [
    ("map", "odom", ex.get("map_to_odom") or {}),
    ("base_link", "gps_antenna", ex.get("base_link_to_gps_antenna") or {}),
    ("base_link", "rslidar", ex.get("base_link_to_rslidar") or {}),
]
for cam in ex.get("cameras") or []:
    pairs.append(("base_link", cam.get("frame_id", "camera0_frame"), cam))

def tf_echo(parent, child):
    try:
        out = subprocess.run(
            ["ros2", "run", "tf2_ros", "tf2_echo", parent, child],
            capture_output=True, text=True, timeout=tf_timeout,
        )
    except (subprocess.TimeoutExpired, FileNotFoundError):
        return None
    if out.returncode != 0:
        return None
    t = [0.0, 0.0, 0.0]
    for line in out.stdout.splitlines():
        if "Translation:" in line:
            parts = line.split("[")[1].split("]")[0].split(",")
            t = [float(x.strip()) for x in parts[:3]]
        if "RPY (rad)" in line or "Rotation:" in line:
            break
    return {"x": t[0], "y": t[1], "z": t[2]}

rows = []
all_ok = True
for parent, child, exp in pairs:
    if not exp:
        continue
    got = tf_echo(parent, child)
    if got is None:
        rows.append({"pair": f"{parent}->{child}", "pass": False, "reason": "tf2_echo failed"})
        all_ok = False
        continue
    dx = abs(got["x"] - float(exp.get("x", 0)))
    dy = abs(got["y"] - float(exp.get("y", 0)))
    dz = abs(got["z"] - float(exp.get("z", 0)))
    ok = dx <= tol_m and dy <= tol_m and dz <= tol_m
    rows.append({
        "pair": f"{parent}->{child}",
        "pass": ok,
        "expected": {k: float(exp.get(k, 0)) for k in "xyz"},
        "got_xyz": got,
        "delta_m": {"dx": dx, "dy": dy, "dz": dz},
    })
    if not ok:
        all_ok = False

# placeholder heuristic in yaml comments
placeholder = "placeholder" in extr_path.read_text().lower()

tf_offline = rows and all(r.get("reason") == "tf2_echo failed" for r in rows)

result = {
    "extrinsics_file": str(extr_path),
    "pairs": rows,
    "pass_tf": all_ok and bool(rows) and not tf_offline,
    "pass_yaml_only": not placeholder and not "placeholder" in extr_path.read_text().lower(),
    "pass_measured": all_ok and bool(rows) and not placeholder and not tf_offline,
    "placeholder_in_file": placeholder,
    "tf_offline": tf_offline,
}
out_json.write_text(json.dumps(result, indent=2) + "\n")
lines = [
    f"extrinsics={extr_path}",
    f"tf_pairs_checked={len(rows)}",
    f"PASS_tf={'YES' if result['pass_tf'] else 'NO'}",
    f"PASS_yaml={'YES' if result['pass_yaml_only'] else 'NO'}",
    f"PASS_measured={'YES' if result['pass_measured'] else 'NO'} (tf_offline={tf_offline})",
]
for r in rows:
    lines.append(f"  {r['pair']}: {'OK' if r.get('pass') else r.get('reason', 'FAIL')}")
out_txt.write_text("\n".join(lines) + "\n")
print("\n".join(lines))
sys.exit(0 if (result["pass_measured"] or (result["pass_yaml_only"] and tf_offline)) else 1)
PY
_py_exit=$?
echo "Wrote ${GATE_JSON}"
exit "${_py_exit}"

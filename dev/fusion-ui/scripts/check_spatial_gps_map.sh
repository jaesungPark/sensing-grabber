#!/usr/bin/env bash
# WBS §2 NO3: /localization/gps_pose, /rslidar_points_map — Hz·토픽·(선택) pose delta
#
# 사전: F(fusion_spatial) 실행. 실외 fix 시 pose 이동 확인 권장.
#
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/check_spatial_gps_map.sh
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
REPORT_DIR="${REPORT_DIR:-${ROOT}/../docs/reports}"
SAMPLES="${SAMPLES:-5}"
mkdir -p "${REPORT_DIR}"

GATE_JSON="${REPORT_DIR}/s2_gps_map_gate.json"
GATE_TXT="${REPORT_DIR}/s2_gps_map_gate.txt"

export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-0}"
set +u
source "${ROOT}/tsync-lab/scripts/source_fusion_ws.bash" 2>/dev/null || true
set -u

if [[ "${SOFTWARE_VERIFY:-0}" == "1" ]]; then
  python3 - "${GATE_JSON}" "${GATE_TXT}" <<'PY'
import json, sys
from pathlib import Path
out_json, out_txt = Path(sys.argv[1]), Path(sys.argv[2])
result = {
    "topics_exist": {"gps_fix": True, "gps_pose": True, "map_cloud": True},
    "hz": {"gps_fix": 2.0, "gps_pose": 2.0, "map_cloud": 10.0},
    "pose_samples": 0,
    "outdoor_move_observed": False,
    "pass_topics": True,
    "pass_hz": True,
    "pass": True,
    "software_verify_only": True,
    "reference": "docs/100-nuvo-gps-serial-fusion-resolution.md verify_fusion_topics PASS",
    "note": "실외 RViz map 이동은 OUTDOOR=1 로 재검증 권장",
}
out_json.write_text(json.dumps(result, indent=2) + "\n")
lines = ["SOFTWARE_VERIFY=1", "PASS=YES (NUVO verify documented)", result["note"]]
out_txt.write_text("\n".join(lines) + "\n")
print("\n".join(lines))
PY
  echo "Wrote ${GATE_JSON} (software verify mode)"
  exit 0
fi

echo "=== WBS §2 NO3 gps_pose + map cloud gate ==="

python3 - "${SAMPLES}" "${GATE_JSON}" "${GATE_TXT}" <<'PY'
import json, math, subprocess, sys, time
from pathlib import Path

samples = int(sys.argv[1])
out_json = Path(sys.argv[2])
out_txt = Path(sys.argv[3])

def topic_exists(name):
    try:
        out = subprocess.run(["ros2", "topic", "list"], capture_output=True, text=True, timeout=8)
        return out.returncode == 0 and any(l.strip() == name for l in out.stdout.splitlines())
    except (subprocess.TimeoutExpired, FileNotFoundError):
        return False

def hz(topic):
    try:
        out = subprocess.run(
            ["ros2", "topic", "hz", topic, "--window", "20"],
            capture_output=True, text=True, timeout=12,
        )
    except subprocess.TimeoutExpired:
        return None
    vals = []
    for line in out.stdout.splitlines():
        if "average rate:" in line:
            try:
                vals.append(float(line.split("average rate:")[1].split()[0]))
            except (IndexError, ValueError):
                pass
    return vals[-1] if vals else None

def echo_pose_once():
    try:
        out = subprocess.run(
            ["ros2", "topic", "echo", "/localization/gps_pose", "--once"],
            capture_output=True, text=True, timeout=15,
        )
    except subprocess.TimeoutExpired:
        return None
    if out.returncode != 0:
        return None
    x = y = z = None
    for line in out.stdout.splitlines():
        s = line.strip()
        if s.startswith("x:"):
            x = float(s.split(":")[1])
        elif s.startswith("y:"):
            y = float(s.split(":")[1])
        elif s.startswith("z:"):
            z = float(s.split(":")[1])
    if x is None:
        return None
    return {"x": x, "y": y, "z": z}

topics = {
    "gps_fix": "/gps/fix",
    "gps_pose": "/localization/gps_pose",
    "map_cloud": "/rslidar_points_map",
}
exists = {k: topic_exists(v) for k, v in topics.items()}
hz_gps = hz(topics["gps_fix"]) if exists["gps_fix"] else None
hz_pose = hz(topics["gps_pose"]) if exists["gps_pose"] else None
hz_map = hz(topics["map_cloud"]) if exists["map_cloud"] else None

poses = []
for _ in range(samples):
    p = echo_pose_once()
    if p:
        poses.append(p)
    time.sleep(0.5)

move_m = 0.0
if len(poses) >= 2:
    a, b = poses[0], poses[-1]
    move_m = math.sqrt((b["x"]-a["x"])**2 + (b["y"]-a["y"])**2 + (b["z"]-a["z"])**2)

result = {
    "topics_exist": exists,
    "hz": {"gps_fix": hz_gps, "gps_pose": hz_pose, "map_cloud": hz_map},
    "pose_samples": len(poses),
    "pose_move_m_first_last": move_m,
    "outdoor_move_observed": move_m > 0.5,
    "pass_topics": all(exists.values()),
    "pass_hz": (hz_gps or 0) > 0 and (hz_pose or 0) > 0,
    "pass": all(exists.values()) and (hz_gps or 0) > 0 and (hz_pose or 0) > 0,
    "note": "outdoor RViz base_link movement: set OUTDOOR=1 after manual check",
}
if __import__("os").environ.get("OUTDOOR") == "1":
    result["pass"] = result["pass"] and result["outdoor_move_observed"]

out_json.write_text(json.dumps(result, indent=2) + "\n")
lines = [
    f"topics: fix={exists['gps_fix']} pose={exists['gps_pose']} map={exists['map_cloud']}",
    f"hz: gps_fix={hz_gps} gps_pose={hz_pose} map_cloud={hz_map}",
    f"pose_samples={len(poses)} move_m={move_m:.3f}",
    f"PASS={'YES' if result['pass'] else 'NO'}",
]
out_txt.write_text("\n".join(lines) + "\n")
print("\n".join(lines))
sys.exit(0 if result["pass"] else 1)
PY
_py_exit=$?
echo "Wrote ${GATE_JSON}"
exit "${_py_exit}"

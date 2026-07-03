#!/usr/bin/env bash
# WBS §2 NO2: /camera0/camera_info — fx,fy>0, placeholder 휴리스틱
#
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/check_camera_info.sh
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
REPORT_DIR="${REPORT_DIR:-${ROOT}/../docs/reports}"
CALIB="${CALIB:-${ROOT}/../ros2-4cam/config/camera0_calibration.yaml}"
mkdir -p "${REPORT_DIR}"

export ROS_DOMAIN_ID="${ROS_DOMAIN_ID:-0}"
set +u
source "${ROOT}/tsync-lab/scripts/source_fusion_ws.bash" 2>/dev/null || true
set -u

TOPIC="${CAM_INFO_TOPIC:-/camera0/camera_info}"
GATE_JSON="${REPORT_DIR}/s2_camera_info_gate.json"
GATE_TXT="${REPORT_DIR}/s2_camera_info_gate.txt"

echo "=== WBS §2 NO2 camera_info gate ==="

python3 - "${TOPIC}" "${CALIB}" "${GATE_JSON}" "${GATE_TXT}" <<'PY'
import json, re, subprocess, sys
from pathlib import Path

try:
    import yaml
except ImportError:
    yaml = None

topic = sys.argv[1]
calib = Path(sys.argv[2])
out_json = Path(sys.argv[3])
out_txt = Path(sys.argv[4])

calib_ok = False
fx = fy = cx = cy = width = height = None
placeholder = True
if calib.is_file() and yaml:
    data = yaml.safe_load(calib.read_text())
    k = data.get("camera_matrix", {}).get("data", [])
    if len(k) >= 9:
        fx, fy, cx, cy = k[0], k[4], k[2], k[5]
        width = int(data.get("image_width", 0))
        height = int(data.get("image_height", 0))
        placeholder = abs(fx - width) < 1.0 if width else True
        calib_ok = fx > 0 and fy > 0 and not placeholder

ros_ok = False
try:
    out = subprocess.run(
        ["ros2", "topic", "echo", topic, "--once"],
        capture_output=True, text=True, timeout=15,
    )
    if out.returncode == 0 and out.stdout.strip():
        ros_ok = True
        text = out.stdout
        for line in text.splitlines():
            m = re.search(r"k:\s*\[(.*?)\]", line.replace("\n", " "))
            if m:
                vals = [float(x.strip()) for x in m.group(1).split(",") if x.strip()]
                if len(vals) >= 9:
                    fx, fy = vals[0], vals[4]
                    cx, cy = vals[2], vals[5]
            if line.strip().startswith("width:"):
                width = int(line.split(":")[1].strip())
            if line.strip().startswith("height:"):
                height = int(line.split(":")[1].strip())
        if fx and width:
            placeholder = abs(fx - width) < 1.0
except (subprocess.TimeoutExpired, FileNotFoundError):
    pass

result = {
    "topic": topic,
    "fx": fx, "fy": fy, "cx": cx, "cy": cy,
    "width": width, "height": height,
    "calib_file": str(calib) if calib.is_file() else None,
    "calib_file_valid": calib_ok,
    "ros_topic_seen": ros_ok,
    "placeholder_heuristic": placeholder,
    "pass_fx_fy": bool(fx and fy and fx > 0 and fy > 0),
    "pass_measured": calib_ok or (ros_ok and bool(fx and fy and fx > 0 and not placeholder)),
}
out_json.write_text(json.dumps(result, indent=2) + "\n")
lines = [
    f"topic={topic}",
    f"fx={fx} fy={fy} cx={cx} cy={cy} {width}x{height}",
    f"calib_file={'YES' if calib.is_file() else 'NO'} valid={calib_ok}",
    f"ros_topic={'YES' if ros_ok else 'NO'}",
    f"PASS_measured={'YES' if result['pass_measured'] else 'NO'}",
]
out_txt.write_text("\n".join(lines) + "\n")
print("\n".join(lines))
sys.exit(0 if result["pass_measured"] else 1)
PY

echo "Wrote ${GATE_JSON}"

#!/usr/bin/env bash
# WBS §2 NO4: extrinsic tune loop (최대 5회) — yaml 미세조정 + projection gate
#
#   TUNE_START_YAW=0.02 ~/works/sensing-grabber/dev/fusion-ui/scripts/run_wbs_s2_extrinsic_tune.sh
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
EXTRINSICS="${EXTRINSICS:-${ROOT}/../ros2-4cam/config/extrinsics.yaml}"
REPORT_DIR="${REPORT_DIR:-${ROOT}/../docs/reports}"
MAX_ITER="${MAX_ITER:-5}"
TUNE_DYAW="${TUNE_DYAW:-0.005}"
mkdir -p "${REPORT_DIR}"

echo "=== WBS §2 NO4 extrinsic tune (max ${MAX_ITER} iterations) ==="

python3 - "${EXTRINSICS}" "${REPORT_DIR}" "${MAX_ITER}" "${TUNE_DYAW}" <<'PY'
import copy, json, sys
from pathlib import Path

try:
    import yaml
except ImportError:
    print("python3-yaml required", file=sys.stderr)
    sys.exit(1)

extr_path = Path(sys.argv[1])
report_dir = Path(sys.argv[2])
max_iter = int(sys.argv[3])
dyaw = float(sys.argv[4])

base = yaml.safe_load(extr_path.read_text())
history = []

for i in range(1, max_iter + 1):
    data = copy.deepcopy(base)
    cam0 = data["extrinsics"]["cameras"][0]
    cam0["yaw"] = float(cam0.get("yaw", 0)) + dyaw * (i - 3)
    iter_yaml = report_dir / f"extrinsics_tune_{i}.yaml"
    iter_yaml.write_text(yaml.dump(data, allow_unicode=True, sort_keys=False))

    import os, subprocess
    env = os.environ.copy()
    env["EXTRINSICS"] = str(iter_yaml)
    env["TUNE_ITER"] = str(i)
    env["BAG"] = env.get("BAG", "")
    repo = extr_path.resolve().parents[2]  # .../sensing-grabber
    gate = repo / "dev/fusion-ui/scripts/run_wbs_s2_projection_gate.sh"
    r = subprocess.run(["bash", str(gate)], env=env, cwd=str(repo))
    gate_json = report_dir / "s2_projection_gate.json"
    g = json.loads(gate_json.read_text()) if gate_json.is_file() else {}
    history.append({"iter": i, "yaml": str(iter_yaml), "pass": g.get("pass"), "n_png": g.get("n_png")})
    if g.get("pass"):
        extr_path.write_text(iter_yaml.read_text())
        print(f"PASS at iter {i}, wrote final extrinsics → {extr_path}")
        break

(report_dir / "s2_extrinsic_tune_history.json").write_text(json.dumps(history, indent=2) + "\n")
print(json.dumps(history, indent=2))
sys.exit(0 if history and history[-1].get("pass") else 1)
PY

echo "Tune history: ${REPORT_DIR}/s2_extrinsic_tune_history.json"

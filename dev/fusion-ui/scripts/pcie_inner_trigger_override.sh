#!/usr/bin/env bash
# pcie_init_card0.sh 이후 — 외부 1PPS 없이 내부 트리거(30Hz)로 영상 확인용
# 운영/퓨전 baseline 은 외부 트리거(mode 3) + 1PPS 권장.
#
#   cd .../CoaxCapture-CCG3-main/Driver/bash
#   sudo ../../dev/fusion-ui/scripts/pcie_inner_trigger_override.sh
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
CCG3_BASH="${ROOT}/CoaxCapture-CCG3-main/Driver/bash"

if [[ "${EUID}" -ne 0 ]]; then
  echo "ERROR: run with sudo" >&2
  exit 1
fi

cd "${CCG3_BASH}"
# shellcheck source=/dev/null
. ./common_fun.sh

set_card 0
echo "Override: card_trigger_signal_mode -> 2 (inner trigger)"
card_trigger_signal_mode "2"
echo "Override: camera_inner_output_fps -> 30 Hz"
camera_inner_output_fps 30
echo "Inner trigger applied (no GPS 1PPS required for frames)."

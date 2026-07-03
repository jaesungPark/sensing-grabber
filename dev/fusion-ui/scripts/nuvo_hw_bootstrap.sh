#!/usr/bin/env bash
# NUVO Step 0 — load_modules + pcie_init + (optional) PTP master
#
#   sudo ~/works/sensing-grabber/dev/fusion-ui/scripts/nuvo_hw_bootstrap.sh --ptp enp0s31f6 P2P
#
# Step 1 (v4l2 ready 후 launch):
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/start_fusion_demo.sh
#
# 주의: multi_camera / ros2 launch 실행 중에는 pcie_init 금지 (/dev/video* busy)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
CCG3_BASH="${ROOT}/CoaxCapture-CCG3-main/Driver/bash"
PTP_TOOL="${ROOT}/CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/timesync_ptp_master.sh"

PTP_IF=""
PTP_MODE="P2P"
INNER_TRIGGER=0

usage() {
  echo "Usage: sudo $0 [--ptp IFACE [E2E|P2P]] [--inner-trigger]"
  echo ""
  echo "  Manual equivalent:"
  echo "    load_modules.sh + pcie_init_card0.sh + timesync_ptp_master.sh"
  echo ""
  echo "  Step 1: start_fusion_demo.sh (launch immediately)"
  echo "  Optional before Step 1: v4l2-ctl --stream-mmap --stream-count=5 -d /dev/video0 --verbose"
  exit 1
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --ptp)
      PTP_IF="${2:-}"; PTP_MODE="${3:-P2P}"; shift 3 || usage ;;
    --inner-trigger) INNER_TRIGGER=1; shift ;;
    -h|--help) usage ;;
    *) echo "Unknown: $1"; usage ;;
  esac
done

if [[ "${EUID}" -ne 0 ]]; then
  echo "ERROR: run with sudo" >&2
  exit 1
fi

if pgrep -af 'multi_camera_publisher' >/dev/null 2>&1; then
  if fuser /dev/video0 >/dev/null 2>&1; then
    echo "WARN: /dev/video0 in use — stop camera launch before pcie_init" >&2
  fi
fi

echo "=== NUVO HW bootstrap (Step 0) ==="

if [[ ! -x "${CCG3_BASH}/load_modules.sh" ]]; then
  echo "ERROR: missing ${CCG3_BASH}/load_modules.sh" >&2
  exit 1
fi
if [[ ! -x "${CCG3_BASH}/pcie_init_card0.sh" ]]; then
  echo "ERROR: missing ${CCG3_BASH}/pcie_init_card0.sh" >&2
  exit 1
fi

cd "${CCG3_BASH}"
echo "--- load_modules ---"
./load_modules.sh
echo "--- pcie_init_card0 ---"
./pcie_init_card0.sh

INNER_SCRIPT="${ROOT}/dev/fusion-ui/scripts/pcie_inner_trigger_override.sh"
if [[ "${INNER_TRIGGER}" -eq 1 ]]; then
  if [[ ! -x "${INNER_SCRIPT}" ]]; then
    echo "ERROR: missing ${INNER_SCRIPT}" >&2
    exit 1
  fi
  echo "--- inner trigger override (lab / no 1PPS) ---"
  "${INNER_SCRIPT}"
fi

if [[ -n "${PTP_IF}" ]]; then
  if [[ ! -x "${PTP_TOOL}" ]]; then
    echo "ERROR: missing ${PTP_TOOL}" >&2
    exit 1
  fi
  echo "--- PTP master ${PTP_IF} ${PTP_MODE} ---"
  (cd "$(dirname "${PTP_TOOL}")" && ./"$(basename "${PTP_TOOL}")" "${PTP_IF}" "${PTP_MODE}")
fi

echo ""
echo "Step 0 done."
echo ""
echo "Optional — confirm camera (manual, when ready):"
echo "  v4l2-ctl --stream-mmap --stream-count=5 -d /dev/video0 --verbose"
echo ""
echo "Step 1 — fusion demo:"
echo "  ~/works/sensing-grabber/dev/fusion-ui/scripts/release_camera_devices.sh --kill   # 재실행 시"
echo "  ~/works/sensing-grabber/dev/fusion-ui/scripts/start_fusion_demo.sh"

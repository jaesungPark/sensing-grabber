#!/usr/bin/env bash
# Step 0 후 1PPS·GPS·chrony 빠른 점검 (sudo 불필요)
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
FIND_PPS="${ROOT}/dev/tsync-lab/scripts/find_active_pps_device.sh"

echo "=== NUVO camera trigger / PPS check ==="

echo ""
echo "--- /dev/pps* ---"
if ls /dev/pps* >/dev/null 2>&1; then
  for sys in /sys/class/pps/pps*/assert; do
    [[ -f "$sys" ]] || continue
    dev="/dev/$(basename "$(dirname "$sys")")"
    echo "  ${dev}: $(cat "$sys" 2>/dev/null || echo '?')"
  done
else
  echo "  (none)"
fi

echo ""
echo "--- active 1PPS probe (3s) ---"
if [[ -x "${FIND_PPS}" ]]; then
  if pps_dev="$("${FIND_PPS}" 3 2>&1)"; then
    echo "  OK: ${pps_dev} assert increasing"
  else
    echo "  FAIL: no increasing /dev/pps* (ZED TIMEpulse -> PC or CCG3 trigger path)"
    echo "        Camera needs 1PPS on CCG3 external trigger when pcie_init mode=3"
  fi
else
  echo "  SKIP: find_active_pps_device.sh missing"
fi

echo ""
echo "--- chrony (if installed) ---"
if command -v chronyc >/dev/null 2>&1; then
  chronyc sources -v 2>/dev/null | head -15 || true
  chronyc tracking 2>/dev/null | head -8 || true
else
  echo "  SKIP: chronyc not installed"
fi

echo ""
echo "--- gpsd fix (if running) ---"
if command -v gpspipe >/dev/null 2>&1; then
  fix="$(timeout 3 gpspipe -w -n 5 2>/dev/null | grep -m1 '"mode"' || true)"
  if [[ -n "${fix}" ]]; then
    echo "  ${fix}"
  else
    echo "  no TPV/mode (no fix or gpsd down)"
  fi
else
  echo "  SKIP: gpspipe not installed"
fi

echo ""
echo "--- v4l2 video0 (launch stopped, 5 frames, 25s max) ---"
if fuser /dev/video0 >/dev/null 2>&1; then
  echo "  SKIP: /dev/video0 busy — stop ros2 launch first"
elif command -v v4l2-ctl >/dev/null 2>&1; then
  out="$(timeout 25 v4l2-ctl --stream-mmap --stream-count=5 -d /dev/video0 2>&1)" || true
  n="$(echo "${out}" | grep -c 'cap dqbuf' || true)"
  if [[ "${n:-0}" -ge 1 ]]; then
    echo "  OK: ${n} dqbuf (expect 5)"
  else
    echo "  FAIL: no dqbuf — external 1PPS missing, or run:"
    echo "    sudo .../nuvo_hw_bootstrap.sh --inner-trigger"
  fi
else
  echo "  SKIP: v4l2-ctl not installed"
fi

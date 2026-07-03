#!/usr/bin/env bash
# NUVO 디스크 정리 — 단계별. 기본: tier1만 (안전).
#
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/disk_cleanup_nuvo.sh           # tier1
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/disk_cleanup_nuvo.sh --tier2 # + 중복 repo
#   ~/works/sensing-grabber/dev/fusion-ui/scripts/disk_cleanup_nuvo.sh --dry-run
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
DRY=0
TIER2=0
for arg in "$@"; do
  case "$arg" in
    --dry-run) DRY=1 ;;
    --tier2) TIER2=1 ;;
  esac
done

_rm() {
  if [[ $# -lt 1 ]]; then return 0; fi
  echo "  rm -rf $*"
  [[ "${DRY}" -eq 1 ]] || rm -rf "$@"
}

_freed=0
_before=$(df -h / | awk 'NR==2 {print $3, $4, $5}')

echo "=== disk cleanup (dry_run=${DRY} tier2=${TIER2}) ==="
echo "Before /: ${_before}"

echo ""
echo "--- Tier1: project temp + logs (safe) ---"
for d in \
  "${ROOT}/robosense_ws/packet_analysis_new" \
  "${ROOT}/robosense_ws/packet_analysis_fixed" \
  "${ROOT}/robosense_ws/packet_60sec_analysis" \
  "${ROOT}/robosense_ws/sync_check10" \
  "${ROOT}/robosense_ws/sync_check13" \
  ; do
  if [[ -d "${d}" ]]; then
    du -sh "${d}" 2>/dev/null || true
    _rm "${d}"
  fi
done
for d in \
  "${ROOT}/ros2-4cam/log" \
  "${ROOT}/robosense_ws/log" \
  "${HOME}/.ros/log" \
  "${HOME}/log" \
  ; do
  if [[ -d "${d}" ]]; then
    du -sh "${d}" 2>/dev/null || true
    _rm "${d}"/*
    mkdir -p "${d}" 2>/dev/null || true
  fi
done
# colcon rebuild 가능
for d in "${ROOT}/ros2-4cam/build" "${ROOT}/robosense_ws/build"; do
  if [[ -d "${d}" ]] && [[ "${TIER2}" -eq 1 ]]; then
    du -sh "${d}" 2>/dev/null || true
    _rm "${d}"
  fi
done

if [[ "${TIER2}" -eq 1 ]]; then
  echo ""
  echo "--- Tier2: duplicate sensing-grabber copies ---"
  for d in \
    "${HOME}/works/sensing-grabber (copy)" \
    "${HOME}/works/sensing-grabber (another copy)" \
    "${HOME}/works/sensing-grabber (5th copy)" \
    "${HOME}/works/sensing-grabber (6th copy)" \
    ; do
    if [[ -d "${d}" ]]; then
      du -sh "${d}" 2>/dev/null || true
      _rm "${d}"
    fi
  done
  if [[ -d "${HOME}/works/robosense_ws(backup)" ]]; then
    du -sh "${HOME}/works/robosense_ws(backup)" 2>/dev/null || true
    _rm "${HOME}/works/robosense_ws(backup)"
  fi
fi

echo ""
_after=$(df -h / | awk 'NR==2 {print $3, $4, $5}')
echo "After /:  ${_after}"
echo ""
echo "Manual (large, review before rm):"
echo "  Desktop JetPack folders  ~200GB+  du -sh ~/Desktop/*"
echo "  Downloads flash images ~150GB+  du -sh ~/Downloads/*"
echo "  ~/jetson_build           ~40GB"
echo "  ~/lidar_cam_test         ~12GB"
echo "  ~/t10_restore*           ~60GB"
echo "  ~/.cache/tracker3        ~6GB   rm -rf ~/.cache/tracker3"

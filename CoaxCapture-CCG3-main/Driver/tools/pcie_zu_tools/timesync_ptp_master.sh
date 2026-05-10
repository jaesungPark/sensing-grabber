#!/bin/bash
# Last modify date: 2023-5-4; 2026-04-25 PHC 인덱스 0 인식 (ethtool -H)
# 2026: gPTP — ptp4l+automotive-master (L2).
#       ethtool -T 에 PTP Hardware Clock: <숫자> 있으면 -H(0 포함), 없으면 -S ( USB enx 등 ).
#       강제: PTP4L_HW=1 → -H, PTP4L_HW=0 → -S
# E2E/P2P: 두 번째 인자 E2E | P2P ( ptpd )
# NOTE(B안, sensing-grabber): killall ptp4l 은 하지 않음(라이다 망 systemd ptp4l 과 공존).
# 2026-04-24: 파일 중복(165줄 이중) 제거, 단일 정본.

SCRIPT_VERSION=v2.6-20260425
NET_DEV=""
PTP_MODE=gPTP
SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)

func_clockdiff_exist() {
    if ! which clockdiff &>/dev/null; then
        echo -e "clockdiff not exist, install" 
        apt-get install iputils-clockdiff
    fi
}

func_ptp_exist() {
    if ! which ptpd &>/dev/null; then
        echo -e "ptpd not exist, install"
        apt-get install ptpd
    fi
    if ! which ptp4l &>/dev/null; then
        echo -e "ptp4l not exist, install"
        apt-get install linuxptp
    fi
}

echo -e "$0 VER: ${SCRIPT_VERSION}"

if [[ $EUID -ne 0 ]]; then
   echo "This script must be run as root" 1>&2
   exit 1
fi

if [ $# -lt 1 ]; then
  echo "Usage: $0 <net-dev> [ptp-mode]"
  echo "  net-dev   : ip link (예: enp0s31f6, enx…)"
  echo "  ptp-mode  : 생략 시 gPTP. E2E | P2P | gPTP"
  echo "  eg1: $0 enp0s31f6                    # gPTP ( ethtool 으로 -H/-S )"
  echo "  eg2: $0 enx... E2E                 # 2번 망 GM ( ptpd )"
  echo "  env: PTP4L_HW=1|0 $0 <dev>  # gPTP 에서 -H / -S 강제"
  exit 1
fi

NET_DEV=${1}
echo -e "net-dev: ${NET_DEV}"

if [ $# -gt 1 ]; then
  PTP_MODE=${2}
fi
echo -e "ptp-mode: ${PTP_MODE}"

func_ptp_exist
func_clockdiff_exist

killall ntpd 2>/dev/null || true
killall ptpd 2>/dev/null || true
# killall ptp4l 2>/dev/null || true   # B안: 라이다 망 ptp4l 유지

if [ x"${PTP_MODE}" = x"E2E" ]; then
    ptpd -C -E -M -i "${NET_DEV}" &
elif [ x"${PTP_MODE}" = x"P2P" ]; then
    ptpd -C -P -M -i "${NET_DEV}" &
elif [ x"${PTP_MODE}" = x"gPTP" ]; then
    if [ x"${PTP4L_HW}" = x"1" ]; then
      PTP4L_TS="-H"
    elif [ x"${PTP4L_HW}" = x"0" ]; then
      PTP4L_TS="-S"
    # PHC 인덱스 0(첫 NIC) 은 "PTP Hardware Clock: 0" — [1-9] 만 보면 0이 빠져 -S로 잘못 떨어짐
    elif ethtool -T "${NET_DEV}" 2>/dev/null | grep -qE "PTP Hardware Clock: [0-9]+"; then
      PTP4L_TS="-H"
    else
      PTP4L_TS="-S"
    fi
    echo "ptp4l: gPTP  ${PTP4L_TS} -m -i ${NET_DEV} -f ${SCRIPT_DIR}/automotive-master.cfg"
    ptp4l ${PTP4L_TS} -m -i "${NET_DEV}" -f "${SCRIPT_DIR}/automotive-master.cfg" &
else
  echo "error ptp-mode: ${PTP_MODE}, use E2E | P2P | gPTP" 1>&2
  exit 1
fi

echo -e "\n> 6, all done"

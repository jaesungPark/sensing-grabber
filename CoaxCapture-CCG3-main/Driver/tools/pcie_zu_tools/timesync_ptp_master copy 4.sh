#!/bin/bash
# Last modify date: 2023-5-4
# 2026: gPTP — ptp4l+automotive-master (L2).
#       ethtool -T 에 PTP Hardware Clock 이 있으면 -H, 없으면 -S ( enx USB 등은 보통 -S 필수 ).
#       강제: PTP4L_HW=1 → -H, PTP4L_HW=0 → -S
# E2E/P2P: 두 번째 인자 E2E | P2P (ptpd)

SCRIPT_VERSION=v2.5-20260423
NET_DEV=""
PTP_MODE=gPTP
SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)

func_clockdiff_exist() {
    which "clockdiff" > /dev/null 2>&1
    if [ $? -ne 0 ]; then
        echo -e "clockdiff not exist, install"
        apt-get install iputils-clockdiff
    fi
}

func_ptp_exist() {
    which "ptpd" > /dev/null 2>&1
    if [ $? -ne 0 ]; then
        echo -e "ptpd not exist, install"
        apt-get install ptpd
    fi

    which "ptp4l" > /dev/null 2>&1
    if [ $? -ne 0 ]; then
        echo -e "ptp4l not exist, install"
        apt-get install linuxptp
    fi
}

echo -e "$0 VER: ${SCRIPT_VERSION}"

#0, check root
if [[ $EUID -ne 0 ]]; then
   echo "This script must be run as root" 1>&2
   exit 1
fi

#1, check param
if [ $# -lt 1 ]; then
  echo "Usage: $0 <net-dev> [ptp-mode]"
  echo "  net-dev   : ip link (예: enp0s31f6, enx…)"
  echo "  ptp-mode  : 생략 시 gPTP (ptp4l + automotive-master.cfg, LiDAR PTP-GPTP)"
  echo "              E2E | P2P | gPTP"
  echo "  eg1: $0 enx…                        # gPTP: ethtool 로 -H/-S 자동 (PHC 없으면 -S)"
  echo "  eg2: $0 enp0s31f6 E2E                # ptpd E2E"
  echo "  env: PTP4L_HW=1|0 $0 <dev>  # gPTP 에서 -H / -S 강제"
  exit 1;
fi

NET_DEV=${1}
echo -e "net-dev: ${NET_DEV}"

if [ $# -gt 1 ]; then
  PTP_MODE=${2}
fi
echo -e "ptp-mode: ${PTP_MODE}"

#2, check ptp4l & clockdiff
func_ptp_exist
func_clockdiff_exist

#3, clear time app in system
# NOTE(B안, sensing-grabber): killall ptp4l 는 하지 않는다. 동일 PC에서 라이다 망 enp* 용
# ptp4l(systemd)이 떠 있을 때 전부 죽여 UnLock·GM 상실이 나는 것을 막는다. A안(그래버 스크립트
# 후 run-ptp4l.sh 재기동)은 B 미적용 환경에서 사용.
killall ntpd 2>/dev/null || true
killall ptpd 2>/dev/null || true
# killall ptp4l 2>/dev/null || true

#4, run ptp
if [ x"${PTP_MODE}" == x"E2E" ]; then
    ptpd -C -E -M -i "${NET_DEV}" &
elif [ x"${PTP_MODE}" == x"P2P" ]; then
    ptpd -C -P -M -i "${NET_DEV}" &
elif [ x"${PTP_MODE}" == x"gPTP" ]; then
    # -H 는 PTP Hardware Clock 이 있을 때만 ( ethtool: "PTP Hardware Clock: none" 이면 -S )
    if [ x"${PTP4L_HW}" = x"1" ]; then
      PTP4L_TS="-H"
    elif [ x"${PTP4L_HW}" = x"0" ]; then
      PTP4L_TS="-S"
    elif ethtool -T "${NET_DEV}" 2>/dev/null | grep -qE "PTP Hardware Clock: [1-9][0-9]*"; then
      PTP4L_TS="-H"
    else
      PTP4L_TS="-S"
    fi
    echo "ptp4l: gPTP  ${PTP4L_TS} -m -i ${NET_DEV} -f ${SCRIPT_DIR}/automotive-master.cfg"
    ptp4l ${PTP4L_TS} -m -i "${NET_DEV}" -f "${SCRIPT_DIR}/automotive-master.cfg" &
else
  echo -e "error ptp-mode: ${PTP_MODE}, use E2E | P2P | gPTP" 1>&2
  exit 1
fi

#6, all done
echo -e "\n> 6, all done"

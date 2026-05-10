#!/bin/bash
# PTP Master 강제 설정 스크립트 (문제 해결)

set -e

echo "========================================================================="
echo "           PTP Master 강제 설정 (Master Only 모드)"
echo "========================================================================="
echo ""

NETWORK_INTERFACE="enp8s0"

# 1. 기존 프로세스 완전 종료
echo "1️⃣  기존 PTP 프로세스 종료"
echo "-------------------------------------------------------------------------"
sudo killall -9 ptp4l 2>/dev/null || true
sudo killall -9 phc2sys 2>/dev/null || true
sleep 2
echo "✅ 종료 완료"
echo ""

# 2. PTP Master 전용 설정 파일 생성
echo "2️⃣  PTP Master 전용 설정 파일 생성"
echo "-------------------------------------------------------------------------"

PTP_CONFIG="/tmp/ptp_master_only.conf"

cat > $PTP_CONFIG << 'EOF'
[global]
# 타임스탬프 설정
tx_timestamp_timeout 10
summary_interval 1
time_stamping hardware

# Master 우선순위 (낮을수록 우선)
priority1 100
priority2 100
clockClass 248
clockAccuracy 0xFE
offsetScaledLogVariance 0xFFFF

# 동작 모드
free_running 0
freq_est_interval 1
assume_two_step 1

# 네트워크 설정
network_transport L2
delay_mechanism E2E

# Master 전용 설정 (중요!)
masterOnly 1
slaveOnly 0

# Announce 메시지 설정
logAnnounceInterval 1
logSyncInterval 0
logMinDelayReqInterval 0
announceReceiptTimeout 3
syncReceiptTimeout 0

# 디버그
verbose 0
use_syslog 0
EOF

echo "✅ 설정 파일: $PTP_CONFIG"
echo ""
cat $PTP_CONFIG
echo ""

# 3. PTP Master 시작
echo "3️⃣  PTP Master 시작 (Master Only 모드)"
echo "-------------------------------------------------------------------------"

PTP_LOG="/tmp/ptp4l_master_only.log"

echo "시작 명령: ptp4l -i $NETWORK_INTERFACE -m -f $PTP_CONFIG"
echo "로그 파일: $PTP_LOG"
echo ""

# 백그라운드 실행
sudo ptp4l -i $NETWORK_INTERFACE -m -f $PTP_CONFIG > $PTP_LOG 2>&1 &
PTP_PID=$!

echo "✅ PTP4L 시작 (PID: $PTP_PID)"
sleep 3

# 4. 프로세스 확인
if ps -p $PTP_PID > /dev/null; then
    echo "✅ 프로세스 실행 중"
else
    echo "❌ 프로세스 시작 실패!"
    cat $PTP_LOG
    exit 1
fi

echo ""

# 5. 초기 로그 확인
echo "4️⃣  초기 로그 확인 (15초 대기)"
echo "-------------------------------------------------------------------------"
sleep 12

tail -n 25 $PTP_LOG

echo ""

# 6. Master 상태 확인
echo "5️⃣  Master 상태 확인"
echo "-------------------------------------------------------------------------"

if grep -q "INITIALIZING to LISTENING" $PTP_LOG; then
    echo "✅ Port 초기화 성공"
fi

if grep -q "LISTENING to MASTER" $PTP_LOG; then
    echo "✅ MASTER 모드 전환 성공!"
elif grep -q "selected.*as best master" $PTP_LOG; then
    echo "⏳ Master 선택됨, MASTER 상태 전환 대기 중..."
else
    echo "⚠️  Master 상태 확인 필요"
fi

echo ""

# 7. CCG3 상태 확인
echo "6️⃣  CCG3 카드 PTP 상태 확인"
echo "-------------------------------------------------------------------------"
echo "CCG3 카드의 PTP 로그를 확인합니다..."
echo ""

if ssh -o ConnectTimeout=3 -o BatchMode=yes root@192.168.2.11 \
    "tail -n 15 /data/bsplog/ptp.log" 2>/dev/null; then
    echo ""
    echo "✅ CCG3 로그 확인 성공"
else
    echo "⚠️  SSH 자동 접속 실패"
    echo ""
    echo "수동 확인:"
    echo "  ssh root@192.168.2.11"
    echo "  tail -f /data/bsplog/ptp.log"
fi

echo ""

# 8. 네트워크 패킷 확인
echo "7️⃣  PTP 네트워크 패킷 확인 (선택사항)"
echo "-------------------------------------------------------------------------"
echo "PTP Announce/Sync 메시지가 전송되는지 확인하려면:"
echo "  sudo tcpdump -i $NETWORK_INTERFACE -n ether proto 0x88f7 -c 10"
echo ""

# 9. 완료 메시지
echo "========================================================================="
echo "                     PTP Master 설정 완료!"
echo "========================================================================="
echo ""
echo "📊 모니터링:"
echo "  • PC 로그: tail -f $PTP_LOG"
echo "  • CCG3 로그: ssh root@192.168.2.11 'tail -f /data/bsplog/ptp.log'"
echo ""
echo "🎯 기대하는 동작:"
echo "  1. PC: LISTENING → MASTER 전환"
echo "  2. CCG3: UNCALIBRATED → SLAVE 전환"
echo "  3. CCG3: master offset 값 출력"
echo ""
echo "⏱️  예상 시간: 30초 ~ 2분"
echo ""

# 10. 실시간 모니터링 옵션
read -p "실시간 PC 로그를 보시겠습니까? (y/n): " -n 1 -r
echo ""

if [[ $REPLY =~ ^[Yy]$ ]]; then
    echo ""
    echo "========================================================================="
    echo "           PC PTP Master 실시간 로그 (Ctrl+C로 종료)"
    echo "========================================================================="
    echo ""
    tail -f $PTP_LOG
fi

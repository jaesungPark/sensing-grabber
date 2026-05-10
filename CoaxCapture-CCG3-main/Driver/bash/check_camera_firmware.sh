#!/bin/bash
# 카메라 펌웨어 버전 및 정보 확인 스크립트
# GMSL 카메라의 펌웨어 버전, 모델명, 센서 ID 등을 확인

. ./common_fun.sh

if [[ $EUID -ne 0 ]]; then
   echo "This script must be run as root" 1>&2
   exit 1
fi

# Set card 0
set_card 0

echo "=========================================="
echo "카메라 펌웨어 버전 및 정보 확인"
echo "=========================================="
echo ""

# 카메라 포트별로 정보 확인 (0~7)
for port in {0..7}; do
    channel=$((port + 1))  # i2c 채널은 1~8
    
    echo "--- 포트 $port (채널 $channel) ---"
    
    # 방법 1: i2c를 통해 카메라 센서 ID 읽기 시도
    # 주의: 카메라 모델에 따라 레지스터 주소가 다를 수 있습니다
    # 일반적인 센서 ID 레지스터: 0x0000, 0x0001 (제조사마다 다름)
    
    # 예시: ISX031 센서의 경우
    # 제조사 ID: 0x0016
    # 모델 ID: 0x0031
    echo "i2c 채널 $channel을 통한 센서 정보 읽기 시도..."
    
    # 센서 제조사 ID 읽기 (일반적인 주소)
    # 주의: 카메라 모델에 따라 레지스터 주소가 다를 수 있습니다
    result1=$($tool_path/serdes_cfg $dev 100 "i2ctransfer -f -y $channel r2@0x40 0x00 0x00" 2>&1)
    result2=$($tool_path/serdes_cfg $dev 100 "i2ctransfer -f -y $channel r2@0x40 0x00 0x01" 2>&1)
    
    if [ $? -eq 0 ]; then
        echo "  센서 레지스터 읽기 성공"
        echo "  결과: $result1 $result2"
    else
        echo "  센서 레지스터 읽기 실패 (카메라가 연결되지 않았거나 다른 주소 사용 가능)"
    fi
    
    # 방법 2: v4l2를 통한 디바이스 정보 확인
    if [ -e "/dev/video$port" ]; then
        echo "  비디오 디바이스: /dev/video$port 존재"
        if command -v v4l2-ctl &> /dev/null; then
            echo "  v4l2 정보:"
            v4l2-ctl --device=/dev/video$port --info 2>&1 | head -10 | sed 's/^/    /'
        fi
    else
        echo "  비디오 디바이스: /dev/video$port 없음"
    fi
    
    echo ""
done

echo "=========================================="
echo "참고 사항:"
echo "1. 카메라 펌웨어 버전은 카메라 제조사별로 다른 레지스터 주소에 저장됩니다."
echo "2. 정확한 펌웨어 버전 확인을 위해서는 카메라 제조사 문서를 참조하세요."
echo "3. 일반적으로 카메라 모델명과 펌웨어 버전은 카메라 본체에 라벨로 표시되어 있습니다."
echo "4. 카메라 제조사에 문의하여 펌웨어 버전 확인 방법을 요청하세요."
echo "=========================================="


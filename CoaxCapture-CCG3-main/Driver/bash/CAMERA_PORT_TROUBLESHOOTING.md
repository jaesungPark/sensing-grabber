# 카메라 포트 4~7번 동작 불가 문제 진단 가이드

> **참고**: 이 가이드는 문제가 발생한 현장에서 사용하거나 업체에 전달하기 위한 문서입니다.

## 문제 상황
- **정상 동작**: 카메라 포트 0~3번 (video0~video3)
- **비정상 동작**: 카메라 포트 4~7번 (video4~video7)
- **스크립트**: 제공된 `pcie_init_card0.sh`는 정상 동작하는 스크립트와 동일

## 1단계: 하드웨어 교체 테스트 (최우선)

### 1.1 카메라 교체 테스트
**업체에 요청할 내용:**
```
카메라 포트 0~3번에서 정상 동작하는 카메라와 4~7번 포트에 연결된 카메라의 
모델명과 사양이 동일한지 확인 부탁드립니다.

테스트 요청:
1. 포트 0~3번에서 사용 중인 카메라를 4~7번 포트로 이동하여 테스트
2. 포트 4~7번에서 사용 중인 카메라를 0~3번 포트로 이동하여 테스트
3. 카메라 모델명과 펌웨어 버전 확인
```

### 1.2 케이블 교체 테스트
**업체에 요청할 내용:**
```
케이블 교체 테스트를 진행해 주시기 바랍니다:

1. 포트 0~3번에서 정상 동작하는 케이블을 4~7번 포트로 이동하여 테스트
2. 포트 4~7번에서 사용 중인 케이블을 0~3번 포트로 이동하여 테스트
3. 케이블 길이, 모델, 제조사 정보 확인
4. 케이블 손상 여부 시각적 확인
```

### 1.3 전원 공급 확인
```
포트 4~7번에 연결된 카메라의 전원 공급 상태를 확인해 주시기 바랍니다:
1. 카메라 전원 LED 상태 확인
2. 전원 케이블 연결 상태 확인
3. 전원 공급 전압 측정 (필요시)
```

## 2단계: 소프트웨어 진단

### 2.1 비디오 디바이스 확인
```bash
# 모든 비디오 디바이스 확인
ls -l /dev/video*

# 각 디바이스 정보 확인
for i in {0..7}; do
    echo "=== /dev/video$i ==="
    v4l2-ctl --device=/dev/video$i --info 2>&1 | head -5
    echo ""
done
```

### 2.2 카드 초기화 로그 확인
```bash
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash
sudo ./pcie_init_card0.sh

# 로그 확인
cat init_card.log | grep -i "serdes\|error\|fail"
```

### 2.3 커널 로그 확인
```bash
# 최근 로그 확인
dmesg | tail -100 | grep -i "video\|camera\|serdes\|error"

# 포트별 에러 확인
dmesg | grep -i "video[4-7]"
```

### 2.4 개별 포트 테스트
```bash
# 포트 4~7번 개별 테스트
for port in 4 5 6 7; do
    echo "=== Testing /dev/video$port ==="
    python3 test_camera_simple.py /dev/video$port 1920 1536
    echo ""
done
```

## 3단계: 설정 확인

### 3.1 스크립트 설정 검증
제공된 스크립트의 포트 4~7번 설정이 올바른지 확인:

```bash
# 스크립트 내용 확인
grep -A 2 "camera_resolution [4-7]" pcie_init_card0.sh
grep -A 2 "camera_serdes_type\[[4-7]\]" pcie_init_card0.sh
```

**현재 설정 (모든 포트 동일):**
- 해상도: 1920x1536
- Serdes 타입: 2 (GMSL2F)
- 포맷: UYVY
- FPS: 30

### 3.2 레지스터 값 확인
```bash
# Serdes 설정 확인 (common_fun.sh의 tool_path 사용)
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash
source ./common_fun.sh
set_card 0

# 포트 4~7번에 해당하는 레지스터 확인
# (구체적인 레지스터 주소는 하드웨어 매뉴얼 참조)
```

## 4단계: 업체 문의 시 포함할 정보

### 4.1 시스템 정보
```bash
# 시스템 정보 수집
uname -a
lspci | grep -i xilinx
lsmod | grep xdma
```

### 4.2 드라이버 정보
```bash
# 드라이버 버전 확인
modinfo xdma
dmesg | grep -i xdma | head -20
```

### 4.3 전체 로그 수집
```bash
# 진단 정보 수집 스크립트
cat > collect_diagnostics.sh << 'EOF'
#!/bin/bash
echo "=== System Information ===" > diagnostics.txt
uname -a >> diagnostics.txt
echo "" >> diagnostics.txt

echo "=== PCIe Card Info ===" >> diagnostics.txt
lspci | grep -i xilinx >> diagnostics.txt
echo "" >> diagnostics.txt

echo "=== Video Devices ===" >> diagnostics.txt
ls -l /dev/video* >> diagnostics.txt
echo "" >> diagnostics.txt

echo "=== Kernel Messages ===" >> diagnostics.txt
dmesg | tail -200 >> diagnostics.txt
echo "" >> diagnostics.txt

echo "=== Init Card Log ===" >> diagnostics.txt
cat init_card.log >> diagnostics.txt 2>/dev/null || echo "No init_card.log" >> diagnostics.txt

echo "Diagnostics saved to diagnostics.txt"
EOF

chmod +x collect_diagnostics.sh
sudo ./collect_diagnostics.sh
```

## 5단계: 업체에 전달할 문의 내용 (초안)

```
안녕하세요.

CCG3-8H Capture Board에서 카메라 포트 4~7번이 동작하지 않는 문제로 문의드립니다.

[현재 상황]
- 포트 0~3번: 정상 동작 확인
- 포트 4~7번: 영상 출력 없음
- 사용 스크립트: 제공해주신 pcie_init_card0.sh (첨부)

[확인 요청 사항]

1. 하드웨어 교체 테스트
   - 포트 0~3번에서 정상 동작하는 카메라를 4~7번 포트로 이동하여 테스트 가능한지 확인 부탁드립니다.
   - 포트 4~7번에 연결된 카메라를 0~3번 포트로 이동하여 테스트 가능한지 확인 부탁드립니다.
   - 동일한 방식으로 케이블 교체 테스트도 진행 부탁드립니다.

2. 카메라 사양 확인
   - 포트 0~3번과 4~7번에 사용된 카메라의 모델명, 펌웨어 버전이 동일한지 확인 부탁드립니다.
   - 카메라 사양서 공유 부탁드립니다.

3. 케이블 사양 확인
   - 사용된 케이블의 모델, 길이, 제조사 정보 확인 부탁드립니다.
   - 케이블 손상 여부 시각적 확인 부탁드립니다.

4. 하드웨어 제약 사항
   - 포트 4~7번 동작을 위한 별도의 설정이나 조건이 필요한지 확인 부탁드립니다.
   - 전원 공급, 신호 레벨, 타이밍 등 하드웨어 측면의 제약 사항이 있는지 확인 부탁드립니다.

5. 진단 정보
   - 첨부된 진단 로그를 확인하여 추가로 필요한 정보가 있으면 알려주시기 바랍니다.

[첨부 파일]
- pcie_init_card0.sh
- diagnostics.txt (진단 정보)
- init_card.log (초기화 로그)
- dmesg 출력 (커널 로그)

빠른 확인 부탁드리며, 추가로 필요한 정보가 있으면 알려주시기 바랍니다.

감사합니다.
```

## 6단계: 추가 확인 사항

### 6.1 하드웨어 매핑 확인
CCG3-8H 카드의 포트 매핑:
- 포트 A, B, C, D, E, F, G, H = 채널 0, 1, 2, 3, 4, 5, 6, 7
- 포트 4~7번은 E, F, G, H 포트에 해당

### 6.2 펌웨어/드라이버 버전
```bash
# 펌웨어 정보 확인 (있는 경우)
cat /sys/class/xdma/version 2>/dev/null || echo "Not available"

# 드라이버 로드 상태
lsmod | grep xdma
```

### 6.3 전원 및 신호 레벨
- 포트 4~7번에 대한 전원 공급이 충분한지 확인
- 신호 레벨이 카메라 요구사항과 일치하는지 확인

## 권장 조치 순서

1. **즉시**: 하드웨어 교체 테스트 (카메라, 케이블)
2. **즉시**: 진단 정보 수집 및 업체 전달
3. **병행**: 소프트웨어 진단 (로그 확인)
4. **업체 문의 후**: 추가 설정 또는 펌웨어 업데이트

## 참고 파일
- `pcie_init_card0.sh`: 카드 초기화 스크립트
- `common_fun.sh`: 공통 함수 정의
- `test_camera_simple.py`: 카메라 테스트 스크립트
- `init_card.log`: 초기화 로그 (실행 후 생성)


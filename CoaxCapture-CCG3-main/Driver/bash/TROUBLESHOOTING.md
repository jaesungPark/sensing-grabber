# CCG3 카메라 문제 해결 가이드

## 현재 문제: "select() timeout" 오류

이 오류는 카메라에서 데이터를 받지 못할 때 발생합니다.

## 체크리스트

### 1. 하드웨어 연결 확인
- [ ] GMSL 카메라가 CCG3-8H 카드에 동축 케이블로 연결되어 있는가?
- [ ] 카메라 전원이 공급되고 있는가? (9V, 최대 4W per cable)
- [ ] 카메라 LED가 켜져 있는가? (카메라 모델에 따라 다름)

### 2. 펌웨어 모드 확인

펌웨어가 YUV 모드로 설정되어 있어야 합니다.

**펌웨어 확인 방법:**
```bash
# 카드에 SSH 접속 (카드 IP: 192.168.2.11)
ssh root@192.168.2.11
# 비밀번호: root

# 펌웨어 타입 확인
env-get.sh
```

**예상 출력:**
- `XXX-YUV`: YUV 모드 (YUYV/UYVY 지원) ✅
- `XXX-RAW`: RAW12 모드 ❌
- `XXX-RAW10`: RAW10 모드 ❌

**펌웨어가 YUV 모드가 아닌 경우:**
1. `pcie_zu_fw-1.3.58-20240529-YUV.tar.gz` 다운로드
2. `/Driver/tools/pcie_zu_tools/` 디렉토리에 복사
3. 펌웨어 업데이트 수행 (FirmwareResources/readme.md 참조)

### 3. 카메라 설정 확인

`pcie_init_card0.sh`에서 설정한 값이 카메라와 일치하는지 확인:

**현재 설정 (pcie_init_card0.sh):**
- 카메라 0-3: 1920x1080
- 카메라 4-7: 3840x2160
- 포맷: UYVY
- 카메라 타입: GMSL2 (1)

**카메라 모델별 지원 해상도:**
- SG1-OX01F10C: 1280x720
- SG2-AR0231C: 1920x1080
- SG3S-ISX031C: 1920x1536
- SG5-IMX490C: 2880x1860
- SG8-AR0820C: 3840x2160

**카메라 타입 (camera_serdes_type):**
- 0: GMSL
- 1: GMSL2 (6G) - 대부분의 GMSL2 카메라
- 2: GMSL2F (3G)

### 4. 해상도 불일치 해결

카메라 모델에 맞게 `pcie_init_card0.sh` 수정:

예: SG3S-ISX031C (1920x1536 지원)
```bash
camera_resolution 1 1920 1536  # 1920x1080 대신
```

### 5. 테스트 방법

**간단한 테스트:**
```bash
cd /home/katech/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash
python3 test_camera_simple.py /dev/video0 1920 1080
```

**수정된 testopencv.py 사용:**
```bash
python3 testopencv.py
```

### 6. 추가 진단

**v4l2-ctl 설치 및 확인:**
```bash
sudo apt install v4l-utils
v4l2-ctl --device=/dev/video0 --info
v4l2-ctl --device=/dev/video0 --list-formats-ext
```

**커널 로그 확인:**
```bash
dmesg | tail -50 | grep -i "video\|camera\|serdes"
```

## 일반적인 해결 방법

1. **카메라 재연결**
   - 카메라 케이블을 분리했다가 다시 연결
   - 전원을 끄고 다시 켜기

2. **카드 재초기화**
   ```bash
   sudo ./pcie_init_card0.sh
   ```

3. **드라이버 재로드**
   ```bash
   sudo ./load_modules.sh
   sudo ./pcie_init_card0.sh
   ```

4. **카메라 설정 수정**
   - 카메라 모델에 맞는 해상도로 `pcie_init_card0.sh` 수정
   - 카메라 타입 확인 및 수정

## 다음 단계

1. 카메라 모델 확인
2. 펌웨어 모드 확인 (env-get.sh)
3. 카메라 설정 수정 (해상도, 타입)
4. 재테스트







# SENSING CCG3-8H 카드 설정 완료 요약

## 진행 완료 사항

### 1. 하드웨어 확인
- ✅ PCIe 카드 인식: Xilinx Device 9038 (10ee:9038)
- ✅ 네트워크 연결: 192.168.2.11 (ping 성공)
- ✅ 카메라 연결: A, B, G, H 포트에 SG3S-ISX031C-GMSL2F-Hxxx 연결

### 2. 드라이버 설치
- ✅ 드라이버 빌드: `xdma.ko` 이미 존재 (이전 빌드)
- ✅ 드라이버 로드: `sudo ./load_modules.sh`
- ✅ 비디오 디바이스 생성: `/dev/video0` ~ `/dev/video7`

### 3. 카드 초기화 설정
**파일:** `pcie_init_card0.sh`

**카메라 설정 (SG3S-ISX031C-GMSL2F-Hxxx):**
- 채널 0 (A 포트): 1920x1536, GMSL2F (2)
- 채널 1 (B 포트): 1920x1536, GMSL2F (2)
- 채널 6 (G 포트): 1920x1536, GMSL2F (2)
- 채널 7 (H 포트): 1920x1536, GMSL2F (2)

**주요 설정:**
```bash
# 해상도
camera_resolution 0 1920 1536
camera_resolution 1 1920 1536
camera_resolution 6 1920 1536
camera_resolution 7 1920 1536

# 카메라 타입 (GMSL2F = 2)
camera_serdes_type[0]=2
camera_serdes_type[1]=2
camera_serdes_type[6]=2
camera_serdes_type[7]=2

# 포맷
video_output_yuv_format 0 "UYVY"
video_output_yuv_format 1 "UYVY"
video_output_yuv_format 6 "UYVY"
video_output_yuv_format 7 "UYVY"

# 트리거 모드
card_trigger_signal_mode "2"  # 내부 트리거
camera_inner_output_fps "30" Hz
```

### 4. 카드 초기화 실행
```bash
sudo ./pcie_init_card0.sh
```
- ✅ 초기화 완료

### 5. 카메라 테스트 결과
- ✅ 채널 0 (A, video0): 정상 작동
- ✅ 채널 1 (B, video1): 정상 작동
- ✅ 채널 6 (G, video6): 정상 작동
- ✅ 채널 7 (H, video7): 정상 작동

## 핵심 설정 포인트

### 카메라 모델 정보
- **모델:** SG3S-ISX031C-GMSL2F-Hxxx
- **해상도:** 1920x1536
- **타입:** GMSL2F (3G) → `camera_serdes_type = 2`

### 포트 매핑
- A, B, C, D, E, F, G, H = 채널 0, 1, 2, 3, 4, 5, 6, 7
- A(0)와 B(1)는 같은 카메라에 연결 (one-divided-two)
- G(6)와 H(7)는 같은 카메라에 연결 (one-divided-two)

### 사용 명령어

**드라이버 로드:**
```bash
cd /home/katech/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash
sudo ./load_modules.sh
```

**카드 초기화:**
```bash
sudo ./pcie_init_card0.sh
```

**카메라 테스트:**
```bash
# 간단한 테스트
python3 test_camera_simple.py /dev/video0 1920 1536

# 영상 출력
python3 view_camera.py /dev/video0 1920 1536

# guvcview 사용
guvcview -d /dev/video0
```

## 참고 사항

### 재부팅 후 작업 순서
1. 드라이버 로드: `sudo ./load_modules.sh`
2. 카드 초기화: `sudo ./pcie_init_card0.sh`
3. 카메라 테스트

### 문제 해결
- 드라이버가 로드되지 않으면: `sudo ./load_modules.sh` 재실행
- 카메라가 동작하지 않으면: `sudo ./pcie_init_card0.sh` 재실행
- 설정 변경 후에는 반드시 `pcie_init_card0.sh` 재실행 필요

### 설정 파일 위치
- 카드 초기화 스크립트: `Driver/bash/pcie_init_card0.sh`
- 공통 함수: `Driver/bash/common_fun.sh`

## 완료 상태
✅ **모든 카메라가 정상적으로 작동합니다!**






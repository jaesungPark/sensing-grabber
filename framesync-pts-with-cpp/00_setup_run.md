# GMSL2 6채널 카메라 캡처 시스템 - 설정 및 실행 가이드

## 프로젝트 개요

NVIDIA Jetson 플랫폼에서 GMSL2 인터페이스로 연결된 6채널 카메라(ISX031)로부터 동시에 프레임을 캡처하고 PTS를 동기화하여 저장하는 C++ 시스템입니다.

---

## 필수 환경 설정

### 1. GStreamer 패키지 설치

```bash
sudo apt-get update
sudo apt-get install -y \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    gstreamer1.0-plugins-base \
    gstreamer1.0-plugins-good \
    gstreamer1.0-tools
```

### 1.1 NVIDIA L4T GStreamer 플러그인 설치 (필수)

이 프로그램은 하드웨어 가속을 위해 `nvvidconv`와 `nvjpegenc` 플러그인을 사용합니다. 다음 패키지를 설치해야 합니다:

```bash
# NVIDIA L4T GStreamer 패키지 설치
sudo apt-get install -y nvidia-l4t-gstreamer

# GStreamer 캐시 초기화
rm -rf ~/.cache/gstreamer-1.0/

# 동적 라이브러리 캐시 업데이트
sudo ldconfig
```

### 1.2 플러그인 설치 확인

```bash
# nvvidconv 확인
gst-inspect-1.0 nvvidconv

# nvjpegenc 확인
gst-inspect-1.0 nvjpegenc
```

각 명령어가 플러그인 정보를 출력하면 정상적으로 설치된 것입니다.

### 2. C++ 빌드 도구

```bash
sudo apt-get install -y build-essential g++ cmake pkg-config
```

### 3. Python 분석 도구 (선택사항)

```bash
sudo apt-get install -y python3 python3-pip
pip3 install pandas matplotlib openpyxl
```

### 4. 카메라 설정

환경 변수 설정 (선택사항, 기본값 사용 가능):

```bash
export CAMERA_DIR="/home/nvidia/Desktop/Camera"  # 기본값
export CAMERA="ISX031"  # 기본값
```

필수 파일 위치:
- `$CAMERA_DIR/nv_nru_isx031.ko`
- `$CAMERA_DIR/init_8xISX031_SEN.sh`
- `$CAMERA_DIR/mv_addr.sh`

---

## 빌드

```bash
# Makefile 사용
make

# 또는 CMake 사용
mkdir -p build && cd build
cmake ..
make
```

---

## 실행

### 기본 실행

```bash
./framesync_pts_cpp
```

### 명령줄 인자

```bash
./framesync_pts_cpp [CAM_COUNT] [CAPTURE_SECONDS] [TIMEOUT_SECONDS] [SAVE_IMAGES]
```

- **CAM_COUNT**: 카메라 개수 (1-6, 기본값: 6)
- **CAPTURE_SECONDS**: 캡처 시간 초 (기본값: 3)
- **TIMEOUT_SECONDS**: 타임아웃 초 (기본값: 자동 계산)
- **SAVE_IMAGES**: 이미지 저장 (0/1, 기본값: 컴파일 시 설정)

### 실행 예제

```bash
./framesync_pts_cpp 6 5        # 6개 카메라, 5초 캡처
./framesync_pts_cpp 4 10       # 4개 카메라, 10초 캡처
./framesync_pts_cpp 6 3 20 0   # PTS만 수집 (이미지 저장 비활성화)
```

### 출력 구조

```
Images/YYYYMMDD_HHMMSS/
├── cam0/          # 이미지 파일 (0001_0000.00ms.jpg 형식)
├── cam1/
├── ...
├── cam0_pts.csv   # PTS 데이터 (Frame,PTS_ms)
└── ...
```

---

## CSV 분석 (선택사항)

```bash
# 최신 캡처 폴더 자동 분석
python3 analyze_csv_pts.py

# 특정 폴더 지정
python3 analyze_csv_pts.py Images/20240101_120000
```

출력: `excel/csv_pts_analysis_*.xlsx`, `charts/*.png`

---

## 문제 해결

### nvvidconv/nvjpegenc 플러그인 없음

**증상**:
```
ERROR: no element "nvvidconv"
ERROR: no element "nvjpegenc"
Failed to start CAM0
```

**해결 방법**:

1. **nvidia-l4t-gstreamer 패키지 설치**:
   ```bash
   # 패키지 설치
   sudo apt-get update
   sudo apt-get install -y nvidia-l4t-gstreamer
   
   # GStreamer 캐시 초기화
   rm -rf ~/.cache/gstreamer-1.0/
   
   # 동적 라이브러리 캐시 업데이트
   sudo ldconfig
   
   # 플러그인 확인
   gst-inspect-1.0 nvvidconv
   gst-inspect-1.0 nvjpegenc
   ```

2. **플러그인 경로 문제 해결**:
   ```bash
   # GStreamer 플러그인 경로 확인
   echo $GST_PLUGIN_PATH
   
   # 수동으로 경로 추가 (필요 시)
   export GST_PLUGIN_PATH=/usr/lib/aarch64-linux-gnu/gstreamer-1.0:$GST_PLUGIN_PATH
   
   # 플러그인 재스캔
   gst-inspect-1.0 --gst-plugin-path=/usr/lib/aarch64-linux-gnu/gstreamer-1.0 nvvidconv
   ```

3. **의존성 문제 해결**:
   ```bash
   # 누락된 의존성 확인 및 설치
   sudo apt-get install -f
   sudo apt-get install -y nvidia-l4t-multimedia nvidia-l4t-multimedia-utils
   ```

4. **시스템 재부팅**:
   - 설치 후에도 플러그인이 보이지 않으면 시스템 재부팅을 시도하세요
   ```bash
   sudo reboot
   ```

### 카메라 초기화 실패

```bash
# 카메라 디렉토리 확인
ls -la $CAMERA_DIR

# 환경 변수 설정
export CAMERA_DIR="/실제/카메라/경로"

# 수동 초기화
cd $CAMERA_DIR
sudo insmod nv_nru_isx031.ko
sudo ./init_8xISX031_SEN.sh
sudo ./mv_addr.sh
```

### /dev/video0 생성 안됨

```bash
# 드라이버 확인
lsmod | grep nv_nru

# 장치 확인
ls -la /dev/video*
```

### 카메라 시작 실패

```bash
# 이전 프로세스 종료
pkill -9 framesync_pts_cpp
pkill -9 gst-launch

# 장치 사용 확인
lsof /dev/video0
```

---

## 시스템 요구사항

- **플랫폼**: NVIDIA Jetson (tegra 커널)
- **JetPack SDK**: **필수 설치** (nvvidconv, nvjpegenc 플러그인 포함)
- **카메라**: ISX031 센서 기반 GMSL2 카메라 (최대 6개)
- **디스크 공간**: 최소 10GB (이미지 저장 시)
- **OS**: Linux (Ubuntu 기반)

**중요**: 이 프로그램은 하드웨어 가속을 위해 JetPack SDK에 포함된 GStreamer 플러그인(`nvvidconv`, `nvjpegenc`)을 사용합니다. JetPack SDK가 설치되지 않으면 프로그램이 실행되지 않습니다.

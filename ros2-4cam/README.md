# ROS2 Camera 패키지 사용 가이드

## 📋 프로젝트 개요

이 패키지는 ROS2 환경에서 GStreamer를 사용하여 카메라 이미지를 캡처하고 ROS2 토픽으로 발행하는 C++ 기반 카메라 퍼블리셔입니다.

**주요 특징:**
- GStreamer 기반 고성능 이미지 캡처
- GPU 하드웨어 가속 지원 (Jetson 플랫폼)
- ROS2 Humble 호환
- IMX390, ISX031 카메라 지원

---

## 🔧 시스템 요구사항

### 필수 하드웨어
- **플랫폼**: NVIDIA Jetson (Jetson AGX Xavier, Jetson Xavier NX 등) 또는 **x86_64** (Coax Capture II 사용 시)
- **카메라**: GMSL2 카메라 (IMX390 또는 ISX031)
- **메모리**: 최소 4GB RAM 권장

**x86 + Coax Capture II** 사용 시에는 [doc/12_x86_coax_capture.md](doc/12_x86_coax_capture.md)를 참조하세요.

### 필수 소프트웨어
- **OS**: Ubuntu 22.04 (Jetson)
- **ROS2**: Humble Hawksbill
- **GStreamer**: 1.0 이상
- **OpenCV**: 4.x (cv_bridge를 통해 자동 설치)

---

## 📦 의존성 설치

### 1. 시스템 패키지 업데이트
```bash
sudo apt-get update
sudo apt-get upgrade -y
```

### 2. 필수 의존성 설치
```bash
sudo apt-get install -y \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    libopencv-dev \
    python3-colcon-common-extensions \
    pkg-config \
    v4l-utils
```

### 3. ROS2 Humble 설치 확인
```bash
# ROS2 Humble이 설치되어 있는지 확인
source /opt/ros/humble/setup.bash
ros2 --version
```

**참고**: ROS2 Humble이 설치되어 있지 않은 경우, [ROS2 공식 설치 가이드](https://docs.ros.org/en/humble/Installation.html)를 참조하세요.

---

## 🏗️ 빌드 방법

### 1. 워크스페이스 구조 확인
압축 파일을 해제한 후 다음 구조를 확인하세요:

```
ros2-camera/
├── CMakeLists.txt
├── package.xml
├── src/
│   ├── camera_publisher.cpp
│   └── camera_publisher -isx031.cpp
├── doc/                    # 문서 디렉토리
└── ros2_ws/
    └── src/
        ├── ros2_camera/    # 메인 패키지 (심볼릭 링크 또는 복사)
        └── vision_opencv/  # cv_bridge 패키지
```

### 2. 패키지 설정
```bash
cd ros2-camera

# ros2_camera 패키지를 워크스페이스에 복사 또는 심볼릭 링크 생성
# 방법 1: 심볼릭 링크 (권장)
ln -s $(pwd) ros2_ws/src/ros2_camera

# 방법 2: 직접 복사
# cp -r . ros2_ws/src/ros2_camera
```

### 3. cv_bridge 빌드 (필요한 경우)
```bash
cd ros2_ws
source /opt/ros/humble/setup.bash

# cv_bridge 빌드
colcon build --packages-select cv_bridge
source install/setup.bash
```

### 4. ros2_camera 패키지 빌드
```bash
cd ros2_ws
source /opt/ros/humble/setup.bash

# ros2_camera 패키지 빌드
colcon build --packages-select ros2_camera

# 빌드 성공 확인
source install/setup.bash
ros2 pkg list | grep ros2_camera
```

**빌드 오류 발생 시:**
- 의존성 패키지가 설치되어 있는지 확인
- `colcon build --packages-select ros2_camera --cmake-args -DCMAKE_VERBOSE_MAKEFILE=ON`으로 상세 빌드 로그 확인

---

## 🎥 카메라 초기화

### IMX390 카메라 사용 시
```bash
# 카메라 드라이버 로드 (경로는 시스템에 따라 다를 수 있음)
cd /home/nvidia/Desktop/Camera  # 또는 실제 카메라 드라이버 경로
sudo insmod nv_nru_imx390.ko
sudo ./init_8xIMXCam.sh
sudo ./mv_addr.sh
```

### 카메라 장치 확인
```bash
# 카메라 장치 확인
ls -l /dev/video*

# 카메라 포맷 확인
v4l2-ctl --device=/dev/video0 --list-formats-ext

# 카메라 정보 확인
v4l2-ctl --device=/dev/video0 --all
```

**장치가 /dev/video4~7 등 다른 번호일 때**: `config/cameras.yaml`에서 각 카메라의 `device`를 실제 경로로 수정한 뒤 재빌드 및 `source install/setup.bash` 후 launch를 다시 실행하세요.

**참고**: 카메라 초기화는 시스템 재부팅 전까지 유지됩니다. 재부팅 후에는 다시 초기화가 필요합니다.

---

## 🚀 실행 방법

### 1. ROS2 환경 설정 (필수)
각 터미널에서 실행해야 합니다:

```bash
source /opt/ros/humble/setup.bash
cd ~/works/ros2-camera/ros2_ws  # 실제 경로로 변경
source install/setup.bash
```

### 2. 기존 프로세스 종료 (중요)
카메라 장치는 한 번에 하나의 프로세스만 사용할 수 있습니다:

```bash
# 기존 프로세스 확인
ps aux | grep camera_publisher
sudo fuser /dev/video0

# 기존 프로세스 종료
pkill -9 camera_publisher
pkill -9 gst-launch
sudo fuser -k /dev/video0 2>/dev/null
```

### 3. 노드 실행

#### GPU 가속 파이프라인 (권장 - 29 FPS)
```bash
ros2 run ros2_camera camera_publisher --ros-args \
  -p gstreamer_pipeline:="v4l2src device=/dev/video0 ! video/x-raw,format=UYVY,width=1920,height=1080,framerate=30/1 ! nvvidconv ! video/x-raw,format=BGRx ! videoconvert ! video/x-raw,format=BGR ! appsink"
```

#### CPU 변환 파이프라인 (대안 - 20-29 FPS)
```bash
ros2 run ros2_camera camera_publisher --ros-args \
  -p gstreamer_pipeline:="v4l2src device=/dev/video0 ! video/x-raw,format=UYVY,width=1920,height=1080,framerate=30/1 ! videoconvert ! video/x-raw,format=BGR ! appsink"
```

#### 파라미터를 사용한 실행
```bash
ros2 run ros2_camera camera_publisher --ros-args \
  -p camera_id:=0 \
  -p width:=1920 \
  -p height:=1080 \
  -p fps:=30
```

### 4. 실행 확인

#### 토픽 확인
```bash
# 새 터미널에서 실행
source /opt/ros/humble/setup.bash
cd ~/works/ros2-camera/ros2_ws
source install/setup.bash

# 토픽 목록 확인
ros2 topic list

# 토픽 발행 주기 확인
ros2 topic hz /camera/image_raw

# 토픽 정보 확인
ros2 topic info /camera/image_raw
```

#### 영상 확인
```bash
# rqt_image_view 실행
ros2 run rqt_image_view rqt_image_view

# 사용법:
# 1. 창이 열리면 좌측 상단 드롭다운 메뉴 클릭
# 2. '/camera/image_raw' 토픽 선택
# 3. 카메라 영상이 표시됩니다
```

---

## ⚙️ 주요 파라미터

| 파라미터 | 타입 | 기본값 | 설명 |
|---------|------|-------|------|
| `camera_id` | int | 0 | 카메라 장치 ID (`/dev/video{camera_id}`) |
| `fps` | int | 30 | 목표 프레임레이트 (FPS) |
| `width` | int | 1920 | 이미지 너비 (픽셀) |
| `height` | int | 1080 | 이미지 높이 (픽셀) |
| `gstreamer_pipeline` | string | - | 커스텀 GStreamer 파이프라인 |

### 파라미터 설정 예제
```bash
# 파라미터 파일 사용
ros2 run ros2_camera camera_publisher --ros-args \
  --params-file /path/to/params.yaml

# 개별 파라미터 설정
ros2 run ros2_camera camera_publisher --ros-args \
  -p camera_id:=1 \
  -p width:=1280 \
  -p height:=720 \
  -p fps:=30
```

---

## 🔍 문제 해결

### 문제 1: 카메라 장치를 찾을 수 없음
```bash
# 해결 방법:
# 1. 카메라 장치 확인
ls -l /dev/video*

# 2. 카메라 초기화 확인
v4l2-ctl --device=/dev/video0 --all

# 3. 카메라 드라이버 재로드
sudo rmmod nv_nru_imx390  # 드라이버 이름은 실제와 다를 수 있음
sudo insmod nv_nru_imx390.ko
```

### 문제 2: 빌드 오류
```bash
# 해결 방법:
# 1. 의존성 재설치
sudo apt-get install --reinstall libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev

# 2. 빌드 디렉토리 정리 후 재빌드
cd ros2_ws
rm -rf build/ install/ log/
colcon build --packages-select ros2_camera
```

### 문제 3: 토픽이 발행되지 않음
```bash
# 해결 방법:
# 1. 노드가 실행 중인지 확인
ros2 node list

# 2. 토픽 목록 확인
ros2 topic list

# 3. 노드 로그 확인
# 노드를 실행한 터미널에서 에러 메시지 확인
```

### 문제 4: FPS가 낮음
```bash
# 해결 방법:
# 1. GPU 가속 파이프라인 사용 (nvvidconv)
# 2. 해상도 낮추기 (1280x720 등)
# 3. 다른 프로세스의 CPU/GPU 사용량 확인
htop
nvidia-smi
```

### 문제 5: GStreamer 파이프라인 오류
```bash
# 해결 방법:
# 1. GStreamer 플러그인 확인
gst-inspect-1.0 nvvidconv
gst-inspect-1.0 v4l2src

# 2. 파이프라인 테스트
gst-launch-1.0 v4l2src device=/dev/video0 ! video/x-raw,format=UYVY,width=1920,height=1080 ! nvvidconv ! video/x-raw,format=BGRx ! videoconvert ! video/x-raw,format=BGR ! fakesink
```

---

## 📚 추가 문서

프로젝트의 `doc/` 디렉토리에 상세한 문서가 포함되어 있습니다:

- `00_개발설계.md`: 프로젝트 설계 문서
- `03_샘플코드설명.md`: 샘플 코드 설명
- `04_환경구축및테스트.md`: 환경 구축 및 테스트 가이드
- `04_환경구축및테스트-imx390.md`: IMX390 카메라 전용 가이드
- `05_시스템구조및시퀀스.md`: 시스템 구조 및 시퀀스 다이어그램
- `12_x86_coax_capture.md`: **x86 / Coax Capture II** 빌드·실행 가이드

---

## 📞 지원 및 문의

기술 지원이 필요한 경우 다음 정보를 포함하여 문의하세요:

1. **시스템 정보**
   - Jetson 모델
   - JetPack 버전
   - ROS2 버전

2. **오류 정보**
   - 오류 메시지 전체 내용
   - 실행 명령어
   - 로그 파일 (있는 경우)

3. **환경 정보**
   - 카메라 모델
   - 카메라 초기화 방법
   - 사용 중인 파이프라인

---

## 📝 라이선스

이 프로젝트는 MIT 라이선스 하에 배포됩니다. 자세한 내용은 `package.xml`을 참조하세요.

---

## 🔄 버전 정보

- **버전**: 1.0.0
- **ROS2 버전**: Humble Hawksbill
- **마지막 업데이트**: 2026-02-03

---

**주의사항:**
- 각 터미널에서 ROS2 환경 설정(`source`)을 실행해야 합니다
- 카메라 초기화는 노드 실행 전에 완료해야 합니다
- 카메라 장치는 한 번에 하나의 프로세스만 사용할 수 있습니다

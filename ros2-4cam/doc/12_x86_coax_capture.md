# x86 / Coax Capture II 환경 가이드

이 문서는 **x86_64 Ubuntu**와 **Coax Capture II(CCG3)** 프레임 그래버 + **ISX031-GMSL2** 카메라로 ros2_camera 패키지를 사용할 때의 빌드·실행 절차를 정리합니다.

## 대상 플랫폼

- **CPU**: x86_64
- **OS**: Ubuntu 22.04
- **하드웨어**: Coax Capture II(CCG3) + ISX031-GMSL2, V4L2 디바이스 `/dev/video0` ~ `/dev/videoN`
- **ROS2**: Humble

x86에서는 Jetson 전용 GStreamer 요소(nvvidconv, nvarguscamerasrc)를 사용하지 않고, **videoconvert**(색변환)와 **videoscale**(리사이즈, 선택)만 사용합니다.

---

## 사전 준비

### 1. 시스템 패키지

```bash
sudo apt-get update
sudo apt-get install -y \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    gstreamer1.0-plugins-good \
    libopencv-dev \
    python3-colcon-common-extensions \
    pkg-config \
    v4l-utils
```

### 2. ROS2 Humble

```bash
source /opt/ros/humble/setup.bash
ros2 --version
```

### 3. Coax Capture II 드라이버 및 초기화

프레임 그래버를 사용하려면 **재부팅 후마다** 아래 순서로 실행해야 합니다.

```bash
cd /path/to/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash

# 1) XDMA 드라이버 로드 (필수)
sudo ./load_modules.sh

# 2) 카드 초기화 (4채널 또는 사용 채널 수에 맞게)
sudo ./pcie_init_card0.sh
```

경로는 실제 sensing-grabber/CoaxCapture-CCG3-main 위치에 맞게 변경하세요.

### 4. 카메라 장치 확인

```bash
ls -l /dev/video*
v4l2-ctl --device=/dev/video0 --list-formats-ext
```

---

## 빌드

```bash
cd /path/to/sensing-grabber/ros2-4cam/ros2_ws
source /opt/ros/humble/setup.bash

colcon build --packages-select ros2_camera
source install/setup.bash
```

---

## 실행

### 파라미터 파일

`config/cameras.yaml`에서 각 카메라의 `device`를 실제 V4L2 경로로 맞춥니다 (예: `/dev/video0` ~ `/dev/video3`).

### 멀티 카메라 실행

```bash
cd /path/to/sensing-grabber/ros2-4cam/ros2_ws
source /opt/ros/humble/setup.bash
source install/setup.bash

ros2 launch ros2_camera multi_camera.launch.py
```

launch 파일이 `config/cameras.yaml`을 참조하도록 되어 있다면, 해당 경로가 install/share에서 올바르게 잡히는지 확인하세요. 필요 시 `--params-file`로 직접 지정할 수 있습니다.

### 토픽 확인

```bash
ros2 topic list
ros2 topic hz /camera0/image_raw
```

---

## x86에서의 동작 차이

| 항목 | Jetson | x86 (Coax Capture II) |
|------|--------|------------------------|
| 색변환 (UYVY→BGR) | nvvidconv (GPU) | videoconvert (CPU) |
| 리사이즈 (scale_width/height) | nvvidconv (GPU) | videoscale (CPU) |
| 카메라 소스 | v4l2src / nvarguscamerasrc | v4l2src만 사용 |

- **4채널 풀해상도**(1920x1536)는 CPU 부하가 클 수 있습니다. `config/cameras.yaml`에서 `scale_width`, `scale_height`를 960x544 등으로 낮추거나, 부하가 크면 **0, 0**으로 두어 리사이즈를 끄고 풀해상도만 사용할 수 있습니다.
- x86 파이프라인 선택은 **런타임**에 자동으로 이루어집니다. (`JETSON_MODEL` 환경변수 또는 `/etc/nv_tegra_release` 파일이 없으면 x86 파이프라인 사용.)

---

## 문제 해결

- **카메라 장치를 찾을 수 없음**: `load_modules.sh` → `pcie_init_card0.sh` 순서 실행 여부, 재부팅 후 재실행 여부 확인.
- **파이프라인 생성 실패**: GStreamer 플러그인 확인 (`gst-inspect-1.0 videoconvert`, `gst-inspect-1.0 videoscale`).
- **FPS가 낮음**: x86에서는 GPU 가속이 없으므로, 해상도 낮추기(scale 사용) 또는 채널 수 줄이기로 부하를 줄일 수 있습니다.

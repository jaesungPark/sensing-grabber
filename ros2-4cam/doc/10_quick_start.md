# 퀵 스타트 가이드

4-Camera ROS2 패키지를 최소 단계로 빌드하고 실행하는 방법입니다.

---

## 1. 사전 요구사항

- Ubuntu 22.04 (Jetson)
- ROS2 Humble
- GMSL2 카메라 4대 (ISX031/IMX390)
- 프로젝트 경로: `~/works/ros2-4cam`

---

## 2. 한 번만 수행 (초기 설정)

### 2.1 의존성 설치

```bash
sudo apt-get update
sudo apt-get install -y \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    libopencv-dev \
    python3-colcon-common-extensions \
    python3-flask \
    pkg-config \
    v4l-utils
```

### 2.2 패키지 심볼릭 링크 및 빌드

```bash
cd ~/works/ros2-4cam
ln -sfn $(pwd) ros2_ws/src/ros2_camera

cd ros2_ws
source /opt/ros/humble/setup.bash
colcon build --packages-select ros2_camera
source install/setup.bash
```

### 2.3 카메라 초기화 (재부팅/재연결 시마다)

```bash
# ISX031 예시 (실제 스크립트는 보드/카메라에 맞게 변경)
cd /home/nvidia/Desktop/Camera
sudo insmod nv_nru_isx031.ko
sudo ./init_8xISX031_SEN.sh
sudo ./mv_addr.sh
```

장치 확인:

```bash
ls -l /dev/video*
# /dev/video0 ~ video3 (또는 video4~7) 등이 보이면 정상
```

---

## 3. 재부팅 후 실행 순서 (매 실행 시)

재부팅 후에는 **아래 순서대로** 진행하면 "Device busy" 등을 피할 수 있습니다.

### 3.1 카메라 초기화 (재부팅/재연결 후 필수)

```bash
# ISX031 예시 (보드에 맞게 경로·스크립트 변경)
cd /home/nvidia/Desktop/Camera
sudo insmod nv_nru_isx031.ko
sudo ./init_8xISX031_SEN.sh
sudo ./mv_addr.sh
```

### 3.2 장치 확인

```bash
ls -l /dev/video*
# /dev/video0 ~ video3(또는 video4~7)가 보이면 정상
```

### 3.3 기존 프로세스 정리 (선택, "Device busy" 발생 시 수행)

launch를 **한 번만** 실행해야 합니다. 이전에 켠 노드가 남아 있으면 아래로 정리한 뒤 다시 실행하세요.

```bash
pkill -9 multi_camera_publisher
pkill -9 gst-launch
sudo fuser -k /dev/video0 2>/dev/null
sudo fuser -k /dev/video1 2>/dev/null
sudo fuser -k /dev/video2 2>/dev/null
sudo fuser -k /dev/video3 2>/dev/null
sleep 2
```

### 3.4 멀티 카메라 launch (터미널 1, 한 번만 실행)

```bash
cd ~/works/ros2-4cam/ros2_ws
source /opt/ros/humble/setup.bash
colcon build --packages-select ros2_camera
source install/setup.bash
pkill -9 multi_camera_publisher
ros2 launch ros2_camera multi_camera.launch.py
```

- **launch는 한 터미널에서 한 번만** 실행합니다. 중복 실행 시 "Device busy"가 납니다.
- 로그에 4대 카메라 통계(총/발행/드롭)가 주기적으로 출력되면 정상입니다.
- GPU 스케일 사용 시 파이프라인 로그에 `width=1280,height=720`가 포함됩니다.

### 3.5 웹 대시보드 (터미널 2)

```bash
cd ~/works/ros2-4cam/ros2_ws
source /opt/ros/humble/setup.bash
source install/setup.bash
cd ~/works/ros2-4cam/web_dashboard
python3 app.py
```

- 브라우저에서 **http://127.0.0.1:8080** 또는 **http://<Jetson IP>:8080** 접속

---

## 4. 실행 확인 (다른 터미널에서)

아래는 **launch 실행 후** 같은 머신의 **새 터미널**에서 워크스페이스를 source한 뒤 수행합니다.

### 4.1 환경 설정 (필수)

**반드시** 새 터미널에서도 아래를 실행해야 `ros2 topic`이 같은 ROS 도메인을 봅니다.

```bash
cd ~/works/ros2-4cam/ros2_ws
source /opt/ros/humble/setup.bash
source install/setup.bash
```

### 4.2 노드·토픽 확인

```bash
# 노드 목록 (multi_camera_publisher 1개만 있어야 함)
ros2 node list

# 토픽 목록 (camera0~3/image_raw 확인)
ros2 topic list
```

- `ros2 topic list`에 **/camera0/image_raw** 등이 보여야 합니다. 보이지 않으면:
  - 터미널 1에서 **launch가 실행 중인지** 확인 (종료되지 않았는지)
  - launch 로그에 "Camera 0 publisher 시작됨" 등이 나왔는지, "GStreamer 초기화 실패"가 없었는지 확인
  - config 변경 후에는 `colcon build --packages-select ros2_camera` 후 launch를 다시 실행

### 4.3 이미지 해상도 확인

```bash
ros2 topic echo /camera0/image_raw --once
```

- **"topic does not appear to be published yet"** 가 나오면:
  1. 터미널 1에서 `ros2 launch ros2_camera multi_camera.launch.py` 가 **실행 중**인지 확인
  2. **이 터미널**에서 `source install/setup.bash` 를 **같은 ros2_ws** 기준으로 했는지 확인
  3. `ros2 topic list` 로 `/camera0/image_raw` 존재 여부 확인 후, 있으면 2~3초 기다렸다가 `--once` 다시 시도
- 출력에서 **width**, **height** 확인:
  - **960, 544** → GPU 스케일 적용됨 (config/cameras.yaml의 scale_width, scale_height 사용)
  - **1920, 1536** → 캡처 해상도 그대로 (스케일 미적용)

### 4.4 발행 주기 확인 (선택)

```bash
ros2 topic hz /camera0/image_raw
# rate 약 15~25 Hz면 양호 (Ctrl+C로 종료)
```

### 4.5 장치 점유 확인 (선택, "Device busy" 디버깅 시)

```bash
sudo fuser -v /dev/video0 /dev/video1 /dev/video2 /dev/video3
```

- **multi_camera_publisher 한 프로세스만** 4개 장치를 사용 중이면 정상입니다. 다른 PID가 보이면 해당 프로세스를 종료한 뒤 launch를 다시 실행하세요.

---

## 5. 장치가 /dev/video4~7 인 경우

`config/cameras.yaml`에서 각 카메라의 `device`를 실제 경로로 수정:

```yaml
cameras:
  0:
    device: "/dev/video4"
  # ...
```

수정 후 `colcon build --packages-select ros2_camera` 및 `source install/setup.bash` 후 launch 재실행.

---

## 6. 참고 문서

- [USER_GUIDE.md](USER_GUIDE.md) - 상세 사용법 및 문제 해결
- [README.md](../README.md) - 전체 패키지 가이드
- [11_성능개선.md](11_성능개선.md) - GPU 사용률 확인 및 지연/성능 개선

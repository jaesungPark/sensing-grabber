# 4-Camera ROS2 DeepStream AI 시스템 사용자 가이드

## 개요

이 시스템은 ISX031 센싱 카메라 4대를 사용하여 실시간 영상을 캡처하고, DeepStream을 통한 AI 객체 검출을 수행하며, 웹 대시보드를 통해 모니터링할 수 있는 ROS2 기반 시스템입니다.

## 시스템 요구사항

### 하드웨어
- NVIDIA Jetson (AGX Xavier, Xavier NX 등)
- ISX031 센싱 카메라 4대
- GMSL2 인터페이스

### 소프트웨어
- Ubuntu 22.04
- ROS2 Humble
- DeepStream SDK
- GStreamer 1.0+
- Python 3.8+

## 설치

### 1. 의존성 설치

```bash
sudo apt-get update
sudo apt-get install -y \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    libopencv-dev \
    python3-flask \
    python3-pip
```

### 2. 웹 대시보드 Python 패키지 설치

```bash
cd web_dashboard
pip3 install -r requirements.txt
```

### 3. 빌드

```bash
cd ~/works/ros2-4cam/ros2_ws
source /opt/ros/humble/setup.bash
colcon build --packages-select ros2_camera
source install/setup.bash
```

## 실행 방법

### 1. 카메라 초기화

ISX031 카메라를 초기화합니다:

```bash
# Desktop Entry를 사용하거나 수동으로 초기화
cd /home/nvidia/Desktop/Camera
sudo insmod nv_nru_isx031.ko
sudo ./init_8xISX031_SEN.sh
sudo ./mv_addr.sh
```

### 2. 카메라만 실행

```bash
ros2 launch ros2_camera camera_only.launch.py
```

### 3. 전체 시스템 실행 (카메라 + AI + 시각화)

```bash
ros2 launch ros2_camera full_system.launch.py
```

### 4. 웹 대시보드 실행

```bash
ros2 run ros2_camera web_dashboard_node
# 또는
python3 web_dashboard/app.py
```

웹 브라우저에서 `http://localhost:8080` 접속

## 토픽 구조

### 카메라 토픽
- `/camera{N}/image_raw` - 원본 이미지 (sensor_msgs/Image)
- `/camera{N}/visualization` - 시각화된 이미지 (sensor_msgs/Image)

### AI 검출 토픽
- `/camera{N}/detections` - 검출 결과 (ros2_camera/DetectionArray)

### 성능 메트릭 토픽
- `/performance/metrics` - 성능 지표 (ros2_camera/PerformanceMetrics)

## 파라미터 설정

### 카메라 설정 (config/cameras.yaml)

```yaml
/**:
  ros__parameters:
    cameras:
      0:
        id: 0
        device: "/dev/video0"
        width: 1920
        height: 1536
        fps: 30
        namespace: "camera0"
        camera_type: "ISX031"
```

### DeepStream 설정 (config/deepstream_config.txt)

모델 경로 및 추론 설정을 수정할 수 있습니다.

## 웹 대시보드

웹 대시보드는 다음 기능을 제공합니다:

- 실시간 4채널 영상 스트리밍
- AI 검출 결과 표시
- 성능 메트릭 모니터링 (FPS, 지연시간, GPU 사용률)
- 검출 객체 개수 표시

## 문제 해결

### "Cannot identify device '/dev/video0'" 오류

카메라 초기화 후에도 `/dev/video0`~`3`이 없으면 이 오류가 납니다.

1. **장치 확인**
   ```bash
   ls -l /dev/video*
   ```
   - 아무것도 없으면: 카메라 초기화 스크립트 실행 (위 "카메라 초기화" 참고).
   - `/dev/video4`, `/dev/video5` 등 다른 번호만 있으면: `config/cameras.yaml`에서 각 카메라의 `device`를 실제 경로로 수정 (예: `"/dev/video4"` ~ `"/dev/video7"`). 수정 후 패키지 재빌드 및 `source install/setup.bash` 후 launch 재실행.

2. **초기화 재실행** (ISX031 예시)
   ```bash
   cd /home/nvidia/Desktop/Camera
   sudo ./init_8xISX031_SEN.sh
   sudo ./mv_addr.sh
   ```

### 웹에서 영상이 보이지 않는 경우

1. **대시보드 실행 여부**: 다른 터미널에서 웹 대시보드를 실행했는지 확인.
   ```bash
   cd ~/works/ros2-4cam/ros2_ws && source install/setup.bash
   cd ~/works/ros2-4cam/web_dashboard && python3 app.py
   ```
2. **브라우저 주소**: `http://127.0.0.1:8080` 또는 `http://<Jetson IP>:8080` 접속.
3. **"영상 대기 중"만 보일 때**: 멀티 카메라 노드가 `/dev/video*`를 열지 못한 상태. 위 "Cannot identify device" 항목대로 카메라 장치 확인 및 `config/cameras.yaml` 수정 후 launch 재실행.
4. **Flask 미설치 시**: `sudo apt-get install -y python3-flask python3-opencv` 또는 `pip3 install flask opencv-python --user`.

### DeepStream 추론이 작동하지 않는 경우

- DeepStream SDK가 올바르게 설치되었는지 확인
- 모델 파일 경로 확인
- GPU 메모리 확인

### 웹 대시보드가 표시되지 않는 경우

- 포트 8080이 사용 중인지 확인
- ROS2 노드가 실행 중인지 확인
- 방화벽 설정 확인

## 성능 최적화

- 해상도 조정 (1920x1536 → 1280x720)
- FPS 조정 (30 → 15)
- GPU 메모리 할당 조정
- DeepStream 배치 크기 조정

## 추가 정보

자세한 내용은 다음 문서를 참조하세요:
- `doc/00_개발설계.md` - 시스템 설계
- `doc/01_구현가이드.md` - 구현 가이드
- `doc/05_시스템구조및시퀀스.md` - 시스템 구조

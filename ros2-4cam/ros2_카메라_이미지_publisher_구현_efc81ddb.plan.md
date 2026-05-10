---
name: ROS2 카메라 이미지 Publisher 구현
overview: C++와 GStreamer를 사용하여 카메라에서 이미지를 캡처하고 ROS2 토픽으로 publish하는 최적화된 노드를 구현합니다. doc 폴더에 개발 가이드를 작성합니다.
todos:
  - id: create_doc_structure
    content: doc 폴더 생성 및 00_개발설계.md, 01_구현가이드.md 파일 작성
    status: completed
  - id: create_package_xml
    content: package.xml 파일 작성 (ROS2 패키지 메타데이터 및 의존성 정의)
    status: completed
  - id: create_cmake
    content: CMakeLists.txt 작성 (빌드 설정 및 라이브러리 링크)
    status: completed
  - id: implement_camera_node
    content: src/camera_publisher.cpp 구현 (GStreamer 캡처, 이미지 변환, ROS2 publish)
    status: completed
  - id: add_optimization
    content: 성능 최적화 적용 (멀티스레딩, 메모리 관리, QoS 설정)
    status: completed
---

# ROS2 카메라 이미지 Publisher 구현 계획

## 아키텍처 개요

```mermaid
graph LR
    A[카메라 하드웨어] -->|GStreamer| B[이미지 캡처]
    B --> C[이미지 변환]
    C --> D[ROS2 Image 메시지]
    D --> E[토픽 Publish]
    E --> F[ROS2 네트워크]
```

## 구현 파일 구조

- `doc/00_개발설계.md` - 전체 아키텍처, 의존성, 토픽 구조
- `doc/01_구현가이드.md` - 코드 설명, 빌드 및 실행 방법
- `src/camera_publisher.cpp` - 메인 노드 구현
- `CMakeLists.txt` - 빌드 설정
- `package.xml` - ROS2 패키지 메타데이터

## 주요 구현 사항

### 1. GStreamer 기반 이미지 캡처

- GStreamer 파이프라인을 사용하여 카메라에서 이미지 스트림 수신
- Jetson 환경에 최적화된 파이프라인 (nvarguscamerasrc 또는 v4l2src)
- 에러 처리 및 재연결 로직

### 2. 이미지 변환 및 최적화

- GStreamer 버퍼를 OpenCV Mat으로 변환
- cv_bridge를 사용하여 sensor_msgs/Image로 변환
- 메모리 효율적인 변환 (zero-copy 가능한 경우 활용)

### 3. ROS2 Publisher

- sensor_msgs/Image 토픽으로 publish
- QoS 설정 (신뢰성, 지속성)
- 발행 주기 제어 (FPS 설정)

### 4. 성능 최적화

- 별도 스레드에서 이미지 캡처 (비동기 처리)
- 메모리 풀링으로 할당 오버헤드 감소
- 타임스탬프 정확도 향상

## 의존성

- ROS2 (Humble/Foxy)
- OpenCV (cv_bridge)
- GStreamer (gstreamer-1.0, gst-app-1.0)
- rclcpp, sensor_msgs, image_transport

## 토픽 구조

- **출력 토픽**: `/camera/image_raw` (sensor_msgs/Image)
- **파라미터**: 
  - `camera_id`: 카메라 장치 ID
  - `fps`: 목표 FPS
  - `width`, `height`: 이미지 해상도
  - `gstreamer_pipeline`: 커스텀 GStreamer 파이프라인
---
name: 4-Camera ROS2 DeepStream AI System
overview: "ISX031 센싱 카메라 4대를 지원하는 ROS2 표준 구조의 멀티 카메라 시스템을 구축하고, DeepStream을 통한 객체 검출 AI 추론을 추가하며, 전시용 시각화 및 웹 대시보드를 구현합니다. (카메라 해상도: 1920x1536)"
todos:
  - id: refactor_multi_camera
    content: 멀티 카메라 Publisher를 ROS2 표준 구조로 리팩토링 (네임스페이스, 파라미터 표준화)
    status: completed
  - id: create_parameter_files
    content: YAML 기반 파라미터 파일 구조 설계 및 구현 (config/cameras.yaml)
    status: completed
  - id: create_launch_files
    content: Launch 파일 작성 (multi_camera.launch.py, full_system.launch.py)
    status: completed
    dependencies:
      - refactor_multi_camera
  - id: integrate_deepstream
    content: DeepStream SDK 통합 및 GStreamer 파이프라인 설계
    status: completed
    dependencies:
      - refactor_multi_camera
  - id: implement_ai_inference
    content: DeepStream 추론 노드 구현 (TensorRT 모델 로딩, 객체 검출)
    status: completed
    dependencies:
      - integrate_deepstream
  - id: create_detection_msgs
    content: 검출 결과를 위한 ROS2 메시지 타입 정의 및 구현
    status: completed
  - id: implement_visualization
    content: 시각화 노드 구현 (바운딩 박스, 라벨, 멀티뷰)
    status: completed
    dependencies:
      - implement_ai_inference
  - id: implement_performance_monitor
    content: 성능 모니터링 노드 구현 (FPS, 지연시간, GPU 사용률)
    status: completed
    dependencies:
      - refactor_multi_camera
      - implement_ai_inference
  - id: create_web_dashboard
    content: 웹 대시보드 구축 (Flask/FastAPI, 실시간 스트리밍, 성능 차트)
    status: completed
    dependencies:
      - implement_visualization
      - implement_performance_monitor
  - id: optimize_performance
    content: 전체 시스템 성능 최적화 및 튜닝
    status: completed
    dependencies:
      - create_web_dashboard
  - id: create_documentation
    content: 사용자 가이드 및 API 문서 작성
    status: completed
    dependencies:
      - optimize_performance
  - id: demo_preparation
    content: 전시용 데모 시나리오 준비 및 테스트
    status: completed
    dependencies:
      - create_documentation
---

# 4-Camera ROS2 DeepStream AI 시스템 개발 계획

## 시스템 아키텍처

```mermaid
graph TB
    subgraph Cameras["4대 카메라"]
        C1[Camera 0<br/>/dev/video0]
        C2[Camera 1<br/>/dev/video1]
        C3[Camera 2<br/>/dev/video2]
        C4[Camera 3<br/>/dev/video3]
    end
    
    subgraph Publishers["카메라 Publisher 노드"]
        P1[CameraPublisher 0]
        P2[CameraPublisher 1]
        P3[CameraPublisher 2]
        P4[CameraPublisher 3]
    end
    
    subgraph Topics["ROS2 토픽"]
        T1["/camera0/image_raw"]
        T2["/camera1/image_raw"]
        T3["/camera2/image_raw"]
        T4["/camera3/image_raw"]
    end
    
    subgraph AI["DeepStream AI 추론"]
        DS1[DeepStream Node 0]
        DS2[DeepStream Node 1]
        DS3[DeepStream Node 2]
        DS4[DeepStream Node 4]
    end
    
    subgraph Output["출력 토픽"]
        O1["/camera0/detections"]
        O2["/camera1/detections"]
        O3["/camera2/detections"]
        O4["/camera3/detections"]
        OV["/camera0/visualization"]
    end
    
    subgraph Display["시각화 및 모니터링"]
        VIZ[Visualization Node]
        METRICS[Performance Monitor]
        WEB[Web Dashboard]
    end
    
    C1 --> P1
    C2 --> P2
    C3 --> P3
    C4 --> P4
    
    P1 --> T1
    P2 --> T2
    P3 --> T3
    P4 --> T4
    
    T1 --> DS1
    T2 --> DS2
    T3 --> DS3
    T4 --> DS4
    
    DS1 --> O1
    DS2 --> O2
    DS3 --> O3
    DS4 --> O4
    
    O1 --> VIZ
    O2 --> VIZ
    O3 --> VIZ
    O4 --> VIZ
    
    VIZ --> OV
    P1 --> METRICS
    DS1 --> METRICS
    METRICS --> WEB
    OV --> WEB
```

## 주요 변경 사항

### 1. 멀티 카메라 Publisher 구조 개선

- **파일**: `src/multi_camera_publisher.cpp`
- ROS2 표준 Node 구조 적용
- 파라미터 표준화 (YAML 파일 지원)
- 각 카메라별 독립적인 스레드 및 GStreamer 파이프라인
- 네임스페이스 기반 토픽 분리 (`/camera{N}/image_raw`)
- **ISX031 센싱 카메라 지원**: 해상도 1920x1536, GMSL2 인터페이스

### 2. DeepStream AI 추론 노드

- **파일**: `src/deepstream_inference_node.cpp`
- GStreamer 파이프라인에 DeepStream 플러그인 통합
- TensorRT 엔진 로딩 및 추론
- 객체 검출 결과를 ROS2 메시지로 발행
- 4개 카메라 스트림 병렬 처리

### 3. 시각화 노드

- **파일**: `src/visualization_node.cpp`
- 바운딩 박스, 라벨, 신뢰도 표시
- 4채널 동시 모니터링 지원
- OpenCV 기반 실시간 렌더링

### 4. 성능 모니터링 노드

- **파일**: `src/performance_monitor_node.cpp`
- FPS, 지연시간, GPU 사용률 추적
- 통계 정보를 토픽으로 발행

### 5. 웹 대시보드

- **파일**: `web_dashboard/` (Python Flask/FastAPI)
- 실시간 영상 스트리밍 (WebRTC 또는 MJPEG)
- 성능 지표 시각화
- 카메라 선택 및 제어 인터페이스

### 6. Launch 파일 및 설정

- **파일**: `launch/multi_camera.launch.py`
- **파일**: `config/cameras.yaml` (카메라 파라미터)
- **파일**: `config/deepstream_config.txt` (DeepStream 설정)

## ROS2 표준 준수 사항

### Node 구조

- `rclcpp::Node` 상속
- Lifecycle Node 고려 (선택적)
- 적절한 네임스페이스 사용

### Parameter 설계

```yaml
# config/cameras.yaml 예시 (ISX031 센싱 카메라)
camera_publisher:
  ros__parameters:
    cameras:
      - id: 0
        device: "/dev/video0"
        width: 1920
        height: 1536  # ISX031 기본 해상도
        fps: 30
        namespace: "camera0"
        camera_type: "ISX031"
      - id: 1
        device: "/dev/video1"
        width: 1920
        height: 1536  # ISX031 기본 해상도
        fps: 30
        namespace: "camera1"
        camera_type: "ISX031"
      - id: 2
        device: "/dev/video2"
        width: 1920
        height: 1536  # ISX031 기본 해상도
        fps: 30
        namespace: "camera2"
        camera_type: "ISX031"
      - id: 3
        device: "/dev/video3"
        width: 1920
        height: 1536  # ISX031 기본 해상도
        fps: 30
        namespace: "camera3"
        camera_type: "ISX031"
```

### 토픽 네이밍

- `/camera{N}/image_raw` - 원본 이미지
- `/camera{N}/detections` - AI 검출 결과
- `/camera{N}/visualization` - 시각화된 이미지
- `/performance/metrics` - 성능 지표

## 개발 단계별 일정

### Phase 1: 멀티 카메라 Publisher (1주)

- [ ] ROS2 표준 구조로 멀티 카메라 노드 리팩토링
- [ ] 파라미터 YAML 파일 구조 설계
- [ ] Launch 파일 작성
- [ ] 4대 카메라 동시 테스트

### Phase 2: DeepStream 통합 (1-2주)

- [ ] DeepStream SDK 설치 및 환경 설정
- [ ] DeepStream 파이프라인 설계
- [ ] TensorRT 모델 로딩 구현
- [ ] ROS2 메시지 변환 (검출 결과)
- [ ] 4채널 병렬 추론 최적화

### Phase 3: 시각화 및 모니터링 (1주)

- [ ] 시각화 노드 구현
- [ ] 성능 모니터링 노드 구현
- [ ] 통합 테스트

### Phase 4: 웹 대시보드 (1주)

- [ ] 웹 서버 구축
- [ ] 영상 스트리밍 구현
- [ ] 대시보드 UI 개발
- [ ] 성능 지표 차트 구현

### Phase 5: 최적화 및 전시 준비 (1주)

- [ ] 성능 튜닝
- [ ] 안정성 테스트
- [ ] 문서화
- [ ] 데모 시나리오 준비

**총 예상 기간: 5-6주**

## 전시 효과 개선 제안

### 1. 실시간 멀티뷰 디스플레이

- 4개 카메라 영상을 한 화면에 동시 표시
- AI 검출 결과 오버레이
- 카메라별 FPS 및 검출 개수 표시

### 2. 인터랙티브 웹 대시보드

- 실시간 영상 스트리밍
- 카메라 전환 기능
- 검출 객체 필터링 (클래스별)
- 성능 그래프 (FPS, 지연시간)

### 3. 성능 벤치마크 모드

- 자동 성능 측정 및 리포트 생성
- GPU/CPU 사용률 모니터링
- 메모리 사용량 추적

### 4. 녹화 및 재생 기능

- 원본 + AI 결과 동시 녹화
- 타임스탬프 기반 검색
- 이벤트 하이라이트 (검출 이벤트)

### 5. 추가 AI 기능 (선택)

- 객체 추적 (Multi-Object Tracking)
- 행동 분석
- 카운팅 기능

## 파일 구조

```
ros2_camera/
├── src/
│   ├── multi_camera_publisher.cpp      # 멀티 카메라 Publisher
│   ├── deepstream_inference_node.cpp    # DeepStream AI 노드
│   ├── visualization_node.cpp          # 시각화 노드
│   ├── performance_monitor_node.cpp    # 성능 모니터링
│   └── include/
│       └── ros2_camera/
│           ├── camera_manager.hpp      # 카메라 관리 클래스
│           └── deepstream_wrapper.hpp  # DeepStream 래퍼
├── launch/
│   ├── multi_camera.launch.py          # 메인 launch 파일
│   ├── camera_only.launch.py           # 카메라만 실행
│   └── full_system.launch.py           # 전체 시스템 실행
├── config/
│   ├── cameras.yaml                    # 카메라 파라미터
│   ├── deepstream_config.txt           # DeepStream 설정
│   └── models.yaml                     # AI 모델 설정
├── web_dashboard/
│   ├── app.py                          # Flask/FastAPI 서버
│   ├── static/                         # 정적 파일
│   └── templates/                      # HTML 템플릿
├── models/                             # AI 모델 파일
│   └── *.engine                        # TensorRT 엔진
└── CMakeLists.txt
```

## 의존성 추가

### CMakeLists.txt

- DeepStream SDK
- TensorRT
- Flask/FastAPI (웹 대시보드용, Python)

### package.xml

- `vision_msgs` (검출 결과 메시지 타입)
- `std_msgs`
- `sensor_msgs`

## 성능 목표

- **카메라 캡처**: 각 카메라 30 FPS 유지 (ISX031, 1920x1536)
- **AI 추론**: 4채널 동시 처리, 각 채널 15-30 FPS
- **전체 지연시간**: < 100ms (캡처 → AI → 시각화)
- **GPU 사용률**: 효율적 활용 (80% 이하 권장)
- **해상도**: ISX031 기본 해상도 1920x1536 지원

## 다음 단계

1. Phase 1부터 순차적으로 진행
2. 각 Phase 완료 후 테스트 및 검증
3. 필요시 중간 단계에서 사용자 피드백 반영
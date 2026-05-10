# 타임스탬프: 누가 쓰고, 무엇을 비교하는가 (시퀀스 + 1ms 관점)

카메라·라이다·백·오프라인 스크립트가 각각 다루는 **시간의 의미**와, **1ms 이내** 비교에 어떤 전제가 필요한지 정리한 문서입니다.  
관련: [21_lower_layer_timestamp_check.md](21_lower_layer_timestamp_check.md), [camera_manager.cpp](../ros2-4cam/src/camera_manager.cpp)

---

## 1. “같은 축”인가

지금 스택에서 비교에 쓰이는 값은 **대부분 ROS 메시지 `header.stamp` (rclcpp Time, 나노초)** 입니다. 이것이 곧 **“노출 중심 시각”**은 아닐 수 있습니다.

- **라이다 (rslidar, `use_lidar_clock` 가정)**: 센서/UDP/SDK가 넣는 시각(또는 PTP에 맞춘 시계)이 `header`(및 포인트 필드)에 실릴 수 있음.
- **카메라**: `use_hardware_timestamp: true`일 때 [`camera_manager.cpp`](../ros2-4cam/src/camera_manager.cpp)는 **`cap.read()` 직후(또는 GStreamer 콜백 직후)** `get_clock()->now()`로 `header.stamp`를 씀. **V4L2 `buf.timestamp`(EOF/SOF 등)는 OpenCV 경로에 노출되지 않음.**
- **rosbag2**: **토픽에 붙은 `header.stamp`를** 기록 (기본 `ros2 bag record`).

따라서 **bag**을 `check_sync_pairs.py` / `check_sync_prev_lidar.py`로 열면, 비교하는 것은 **“두 토픽이 메시지마다 가진 header 시각”**이고, **라이다 vs 카메라의 “정의”**가 다를 수 있습니다.

---

## 2. 시퀀스(처리·비교) — mermaid

### 2.1 런타임: 센서에서 ROS 토픽까지

```mermaid
sequenceDiagram
  participant Trig as GrabberTrigger
  participant V4L as V4L2Driver
  participant OCv as OpenCV_capread
  participant RCL as ROS2Clock
  participant Pub as multi_camera_publish
  participant Ld as rslidar_sdk
  participant Bag as rosbag2

  Trig->>V4L: frame_e.g.10Hz
  V4L->>OCv: buffer_V4L2_ts_not_exposed
  OCv->>RCL: after_read_now
  RCL-->>Pub: header_stamp
  Note over Ld,Pub: LiDAR header semantics may differ from image
  Ld-->>Bag: rslidar_header_stamp
  Pub-->>Bag: image_header_stamp
```

### 2.2 백: 녹화되는 것

```mermaid
flowchart LR
  subgraph topics [Topics]
    IMG["/camera0/image_raw"]
    LID["/rslidar_points"]
  end
  subgraph storage [rosbag2]
    R["message plus header.stamp"]
  end
  IMG --> R
  LID --> R
```

### 2.3 오프라인: Python 스크립트가 비교하는 것

```mermaid
flowchart TB
  subgraph input [Input]
    B[bag_file]
  end
  subgraph scripts [check_sync_scripts]
    S1["nearest: per camera t pick nearest lidar msg"]
    S2["prev_lidar: camera t minus previous lidar t"]
  end
  subgraph output [Output]
    D1[delta_ms_stats]
  end
  B --> S1
  B --> S2
  S1 --> D1
  S2 --> D1
```

- **nearest**: “**같은 시각에 가장 가깝다**” → 10Hz면 **대개 수~수십 ms** 범위.
- **prev_lidar**: “**이전 라이다**와의 차이” → **~80~90ms**가 **한 주기(100ms) 분**으로 **크게** 보일 수 있어, **물리 85ms 지연**으로 단정하긴 어렵다.
- **구현(저장소):** `source /opt/ros/<distro>/setup.bash` 뒤 [`dev/tsync-lab/scripts/bag_header_stamp_sync.py`](tsync-lab/scripts/bag_header_stamp_sync.py) — `--bag`에는 rosbag2 **디렉터리**(`…/session_01` 등)를 지정, `--mode nearest|prev|both` 로 동일 통계.

---

## 3. 1ms 이내로 “확인”하려면

**비교 대상(노출 중심, SOF, read 시각, 스캔 기준)을 먼저 정의**해야 합니다.

| 목표 | 난이도 | 주로 필요한 것 |
|------|--------|----------------|
| 두 메시지 `header` 차이 &lt; 1ms (같은 ROS 시계) | 매우 어려움 | PTP+`phc2sys` 등 **단일 시계**, **동일한 스탬프 정의**, 드라이버/SDK가 **같은 이벤트**를 박을 수 있을 것. **OpenCV+now**만으로는 **노출**과 **1ms**를 맞추기 어려운 경우가 많음. |
| 전기/오실로 “트리거 동시” | 측정 gold | 스코프, 그래버 트리거 + 라이다 PPS/동기 |
| 소프트에서 1ms “느낌” | `nearest` 분포의 **이상치 제거**·짧은 구간 | **~15ms** mean이면 **1ms**를 **header 비교만**으로 단정하긴 어려움. |

**1ms(또는 “동시”의 물리)** 를 **증명**하려면 **하드(트리거, PPS, PHC, 스코프)** 가 **근거**에 가깝습니다. **`header`만**으로 1ms 검증은, **현재** 카메라가 **`read` 직후** 스탬프이면 **보수적으로** 어렵다고 보는 편이 안전하고, **V4L2/그래버** ioctl로 **캡처 ts**를 같이 쓰는 쪽이 후속입니다.

권장 순서(요지):

1. PTP **Locked** + (가능) **phc2sys**로 **호스트–라이다** 시계 맞춤.  
2. `v4l2-ctl` `cap dqbuf` **ts**로 **하드 프레임 간격** 확인 ([21](21_lower_layer_timestamp_check.md)).  
3. 1ms급: **같은 트리거/같은 시계**에 대한 **문서/오실**; 소프트는 **nearest 분포·고정 offset**을 보수적으로.

---

## 4. “왜 1ms가 어려운가” (개념)

```mermaid
flowchart TB
  subgraph time_axis [same_ROS_time_assumption]
    T0[LiDAR_scan_event]
    T1[cam_capture_EOF_SOF]
    T2[header_uses_read_then_now]
  end
  T0 -->|same_event_definition_helps_1ms_test| T1
  T1 --> T2
  T1 -.->|read_latency| T2
```

- **T1**과 **T2**는 **read 지연**으로 쉽게 벌어질 수 있어, `header`가 **T2**이면 **T0·T1**과의 **1ms** 비교는 정의에 따라 **불가능에 가깝**을 수 있음.

---

## 5. 한 줄 요약

| 항목 | 내용 |
|------|------|
| 시퀀스 | 그래버/V4L2 → `read` → **ROS time** → `Image.header` → **bag** → **스크립트가 `header` delta** |
| 스크립트 | **nearest** vs **prev_lidar**는 **서로 다른 delta 의미** |
| 1ms | **하드(트리거/PTP/캡처 SOF) + 동일 정의** 없이 `header`만으로는 **보수적**으로 어려움 |

---

## 관련 문서

- [20-lidar-user-guide.md](20-lidar-user-guide.md) (PTP)  
- [22_single_camera_verification_guide.md](22_single_camera_verification_guide.md)  
- [14_현재까지의문제.md](../ros2-4cam/doc/14_현재까지의문제.md)

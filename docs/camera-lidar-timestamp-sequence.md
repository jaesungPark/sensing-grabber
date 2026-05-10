# 카메라·라이다 `header.stamp` 추출 시점 (Mermaid 시퀀스)

ROS2 bag·퓨전에서 비교하는 값은 대부분 **`sensor_msgs`의 `header.stamp`** 입니다.  
이 문서는 저장소 구현(`ros2_camera` `CameraManager`, RoboSense `rslidar_sdk`) 기준으로 **어떤 순간**에 시각이 찍히는지 **시퀀스**로 정리합니다.

관련: [`dev/23_timestamp_header_sync_and_1ms.md`](../dev/23_timestamp_header_sync_and_1ms.md), [`PTP-ZU-PC-gPTP-developer-guide.md`](./PTP-ZU-PC-gPTP-developer-guide.md)

---

## 1. 공통: 최종으로 메시지에 실리는 위치 (카메라)

모든 캡처 경로는 마지막에 **`CameraManager::publishImage`**에서 `header.stamp`가 확정됩니다.

```mermaid
sequenceDiagram
  participant Cap as 캡처 경로<br/>(GST / OpenCV / V4L2 MMAP)
  participant Q as frame_queue_
  participant Pub as publishImage()
  participant RCL as rclcpp::Clock<br/>(ROS time)
  participant ROS as /camera0/image_raw

  Cap->>Q: ImageSlot { mat, use_capture_stamp, stamp_ros }
  Q->>Pub: pop → publishImage(mat, use_capture_stamp, stamp_ros)
  alt use_capture_stamp == true
    Pub->>ROS: header.stamp = stamp_ros
  else use_capture_stamp == false
    Pub->>RCL: now()
    RCL-->>Pub: t
    Pub->>ROS: header.stamp = t (발행 직전 시각)
  end
```

- **`use_capture_stamp`**: `use_hardware_timestamp`가 true이고, `stamp_ros`가 유효할 때 켜짐(경로별로 `stamp_ros` 내용이 다름).
- **false**이면 **노출·버퍼와 무관하게** **퍼블리시 시점** `now()`에 가깝습니다.

---

## 2. 카메라 — GStreamer (`use_opencv_capture: false`)

`app_sink` 콜백에서 프레임을 받은 **직후**, `use_hardware_timestamp`이면 **`get_clock()->now()`** 를 `stamp_ros`에 넣습니다. **GStreamer 버퍼 PTS/DTS는 이 경로에서 쓰지 않습니다.**

```mermaid
sequenceDiagram
  participant GST as GStreamer 파이프라인
  participant Sink as app_sink 콜백
  participant RCL as get_clock()->now()
  participant Q as frame_queue_
  participant Pub as publishImage

  GST->>Sink: GstBuffer (샘플 도착)
  Sink->>Sink: Mat 복사, 프로파일링
  alt use_hardware_timestamp
    Sink->>RCL: now() — 콜백 시점
    RCL-->>Sink: capture_stamp → stamp_ros
  else
    Note over Sink: stamp_ros 비어 있음, use_capture_stamp off 가능
  end
  Sink->>Q: push ImageSlot
  Q->>Pub: → 위 1절 publishImage
```

**의미:** “**샘플이 유저스페이스 콜백에 도달한 뒤**”의 ROS 시계. **센서 노출 시작**과 1:1이 아닐 수 있습니다.

---

## 3. 카메라 — OpenCV `VideoCapture` (`use_opencv_capture: true`, `use_v4l2_buffer_timestamp: false`)

`cap.read()`가 **반환된 직후** `get_clock()->now()` → `stamp_ros` ( `use_hardware_timestamp`일 때).

```mermaid
sequenceDiagram
  participant V4L as 커널/드라이버
  participant Cap as OpenCV cap.read()
  participant RCL as get_clock()->now()
  participant Q as frame_queue_
  participant Pub as publishImage

  V4L-->>Cap: 프레임 버퍼
  Cap->>Cap: Mat 채움, 색/리사이즈
  alt use_hardware_timestamp
    Cap->>RCL: read 직후 now()
    RCL-->>Cap: stamp_after_read
  end
  Cap->>Q: push ImageSlot(stamp_ros)
  Q->>Pub: → 1절 publishImage
```

**의미:** V4L2 `DQBUF`의 `buffer.timestamp`는 **OpenCV `read` 경로에서 직접 쓰지 않음**(`dev/23` 주석과 동일).

---

## 4. 카메라 — V4L2 MMAP + DQBUF (`use_v4l2_buffer_timestamp: true`)

`V4l2MmapCapture::readFrameBgr`가 **`struct v4l2_buffer`의 timestamp**를 읽어 ROS `Time`으로 변환한 값이 `stamp`로 들어갑니다.

```mermaid
sequenceDiagram
  participant HW as UVC/카메라 하드웨어
  participant Kern as V4L2 드라이버
  participant MMAP as V4l2MmapCapture
  participant RCL as ROS Time 변환
  participant Q as frame_queue_
  participant Pub as publishImage

  HW->>Kern: 캡처 완료(드라이버 정의 시각)
  MMAP->>Kern: VIDIOC_DQBUF
  Kern-->>MMAP: v4l2_buffer.timestamp (sec/usec)
  MMAP->>RCL: wall-clock 정렬 + rclcpp::Time
  RCL-->>MMAP: stamp
  MMAP->>Q: push ImageSlot( stamp = buffer TS 기반)
  Q->>Pub: → 1절 publishImage
```

**의미:** `use_hardware_timestamp`일 때 `stamp`는 **커널/드라이버가 붙인 버퍼 시각**에 **가장 근접** (기구·rolling shutter “한 줄”과는 별도일 수 있음).

---

## 5. 라이다 (RoboSense rslidar_sdk) — PointCloud2 `header.stamp`

온라인 LiDAR(`msg_source: 1`)에서 패킷이 들어와 디코더가 **한 프레임(스캔) 단위** `LidarPointCloudMsg`를 만들고, `rs_msg.timestamp`(초)가 **`toRosMsg`**에서 `header.stamp`로 변환됩니다. (`source_pointcloud_ros.hpp`)

```mermaid
sequenceDiagram
  participant L as LiDAR 장치
  participant UDP as 네트워크(MSOP/DIFOP)
  participant SDK as rslidar_sdk 디코더
  participant PC as LidarPointCloudMsg<br/>(timestamp double)
  participant Conv as toRosMsg()
  participant ROS as /rslidar_points

  L->>UDP: 패킷 스트림
  UDP->>SDK: MSOP 등
  SDK->>SDK: 스캔/포인트 합성, 시각 산출
  Note over SDK,PC: use_lidar_clock / ts_first_point 등에 따라<br/>timestamp 의미가 결정
  SDK->>PC: rs_msg.timestamp, points
  PC->>Conv: toRosMsg(rs_msg)
  Conv->>Conv: sec = floor(ts),<br/>nanosec = frac*1e9
  Conv->>ROS: PointCloud2.header.stamp
```

- **`use_lidar_clock: true`**: 위 `timestamp`가 **라이더(또는 센서가 기준으로 하는) 시계** 쪽(설정·펌웨어에 따름).  
- **`ts_first_point` / last**: 기구식의 경우 **한 회전**을 **첫 점/마지막 점** 기준으로 찍을지가 갈립니다(매뉴얼 `02_parameter_intro.md`).

---

## 6. 카메라 vs 라이다 — “같은 물리 시각?”을 한눈에 (비교)

```mermaid
flowchart TB
  subgraph cam["카메라 (이 저장소)"]
    C1["GStreamer: 콜백 직후 now()"]
    C2["OpenCV read: read 직후 now()"]
    C3["V4L2 MMAP: DQBUF buffer.timestamp → ROS Time"]
  end
  subgraph lidar["라이다 (rslidar_sdk)"]
    L1["디코더가 산출한 스캔 시각 → rs_msg.timestamp → header.stamp"]
  end
  cam --> Bag["rosbag2: msg.header.stamp"]
  lidar --> Bag
  Bag --> Note["퓨전/스크립트는 둘 다 `header`만 직접 비교\n→ 이벤트 정의가 다르면 **고정 offset(캘리브)** 또는 **하드웨어 동기** 검토"]
```

---

## 7. 소스 코드 기준 (참고)

| 항목 | 위치 (워크스페이스) |
|------|---------------------|
| 카메라 `header.stamp` 최종 | `ros2-4cam/src/camera_manager.cpp` — `publishImage` |
| GStreamer `stamp_ros` | 동일 — `gstreamerSinkCallback` |
| OpenCV `read` | 동일 — `opencvReadLoop` |
| V4L2 MMAP | 동일 — `v4l2MmapCaptureLoop` + `v4l2_mmap_capture` |
| 라이다 PointCloud2 | `robosense_ws/src/rslidar_sdk/src/source/source_pointcloud_ros.hpp` — `toRosMsg` |
| 라이다 드라이버 clock 옵션 | `robosense_ws/src/rslidar_sdk/config/config.yaml` — `use_lidar_clock`, `ts_first_point` |

---

## 8. 보정(Δ) 실험용 스크립트 (저장소)

| 스크립트 | 역할 |
|----------|------|
| `dev/tsync-lab/scripts/estimate_stamp_offset_from_bag.py` | bag **겹침 구간**에서 `(nearest_lidar_stamp - cam_stamp)` 중앙값 → **`stamp_offset_sec` 후보** 출력 |
| `dev/tsync-lab/scripts/stamp_offset_republisher.py` | 런타임: Image/PointCloud2에 **`header.stamp += stamp_offset_sec`** 한 토픽을 **별 이름**으로 재발행 (퓨전이 보정 토픽만 구독하도록 검증) |

상세 사용법은 각 파일 상단 docstring 참고.

---

*문서 버전: 기준 소스는 저장소 현재 트리에 따름. GStreamer/드라이버·펌웨어에 따라 “노출 시작”과의 오차는 별도 측정(캘리브·SYNC)이 필요할 수 있음.*

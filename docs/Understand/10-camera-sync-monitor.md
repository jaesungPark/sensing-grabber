# 10 — Camera & Sync Monitor (C++)

**읽는 시간:** 45분 · **선행:** [09-launch-orchestration.md](09-launch-orchestration.md), [03-sensor-to-monitor.md](03-sensor-to-monitor.md) · **목표:** `/camera0/image_raw` 생성 경로와 **`lidar_drop` 판정 코드**를 함수 단위로 설명

Track 1 [03](03-sensor-to-monitor.md)은 drop **의미**를, 이 문서는 **구현 위치**를 다룹니다.

---

## 클래스 구성도

```mermaid
flowchart TB
  MCP[multi_camera_publisher Node]
  CM0[CameraManager cam0]
  CM1[CameraManager cam1..N]
  Topic["/cameraN/image_raw"]

  MCP --> CM0
  MCP --> CM1
  CM0 --> Topic
```

| 클래스 | 파일 | 역할 |
|--------|------|------|
| `MultiCameraPublisher` | [multi_camera_publisher.cpp](../../ros2-4cam/src/multi_camera_publisher.cpp) | YAML `cameras.*` 로드 → N× `CameraManager` |
| `CameraManager` | [camera_manager.cpp](../../ros2-4cam/src/camera_manager.cpp) | 캡처 스레드 + publish |
| `FusionSyncMonitorNode` | [fusion_sync_monitor_node.cpp](../../ros2-4cam/src/fusion_sync_monitor_node.cpp) | Hz·drop·Δt → `SyncStatus` |

---

## MultiCameraPublisher — 초기화

```33:40:ros2-4cam/src/multi_camera_publisher.cpp
  void initialize()
  {
    auto shared_this = std::static_pointer_cast<rclcpp::Node>(shared_from_this());
    for (const auto& config : camera_configs_) {
      auto manager = std::make_shared<CameraManager>(shared_this, config);
      camera_managers_.push_back(manager);
    }
```

`loadCameraConfigs()` (L51–)가 `params_file`의 `cameras.0.device`, `width`, `fps`, `use_opencv_capture` 등을 declare/get 합니다.

NUVO 1ch demo: `cameras.yaml` → camera0만 활성.

---

## CameraManager — 캡처 → publish 시퀀스

```mermaid
sequenceDiagram
  participant Cap as CaptureThread
  participant Queue as frame_queue_
  participant Pub as captureThread loop
  participant ROS as image_pub_

  loop running
    Cap->>Cap: opencvCaptureLoop / v4l2Mmap
    Cap->>Queue: push ImageSlot
    Cap->>Cap: notify frame_cv_
    Pub->>Queue: pop slot
    Pub->>ROS: publishImage(mat, stamp)
  end
```

### 캡처 분기 (`opencvCaptureLoop`)

```397:404:ros2-4cam/src/camera_manager.cpp
void CameraManager::opencvCaptureLoop()
{
  if (config_.use_v4l2_buffer_timestamp) {
    v4l2MmapCaptureLoop();
    return;
  }
  opencvReadLoop();
}
```

| 경로 | 함수 | stamp 출처 |
|------|------|------------|
| V4L2 MMAP | `v4l2MmapCaptureLoop` | DQBUF hardware timestamp |
| OpenCV | `opencvReadLoop` | `use_hardware_timestamp` 또는 `now()` |
| GStreamer | (Jetson 경로) | pipeline callback |

x86 NUVO 기본: `use_opencv_capture: true` → OpenCV V4L2.

### publishImage — ROS Image 발행

```645:664:ros2-4cam/src/camera_manager.cpp
void CameraManager::publishImage(
  const cv::Mat& frame, bool use_capture_stamp, const rclcpp::Time& stamp_ros)
{
    ...
    header.stamp = use_capture_stamp ? stamp_ros : parent_node_->now();
    ...
    image_pub_.publish(img_msg);
```

토픽 이름은 config namespace (`camera0` → `/camera0/image_raw`).

---

## FusionSyncMonitorNode — 설계도

```mermaid
flowchart TB
  subgraph inputs [Subscriptions BEST_EFFORT]
    CamSub["onCamera Image"]
    LidSub["onLidar PointCloud2"]
    GpsSub["onGps NavSatFix optional"]
  end
  subgraph state [Internal State]
    CamStats[StreamStats cam_]
    LidStats[StreamStats lidar_]
    LidWin[lidar_stamp_ns_ deque max 64]
    DeltaWin[recent_nearest_delta_ms_ deque max 10]
  end
  subgraph timer [Wall timer 1Hz]
    Pub[publishStatus]
  end
  CamSub --> CamStats
  CamSub --> DeltaWin
  LidSub --> LidStats
  LidSub --> LidWin
  GpsSub --> gps_
  CamStats --> Pub
  LidStats --> Pub
  DeltaWin --> Pub
  Pub --> Out["/fusion/sync_status"]
```

### 생성자 — drop gap · 구독 · timer

```60:93:ros2-4cam/src/fusion_sync_monitor_node.cpp
    const double cam_gap_ms = (expected_cam_hz_ > 0.0) ? (1000.0 / expected_cam_hz_) * 1.5 : 150.0;
    ...
    cam_sub_ = create_subscription<sensor_msgs::msg::Image>(... onCamera ...);
    lidar_sub_ = create_subscription<sensor_msgs::msg::PointCloud2>(... onLidar ...);
    timer_ = create_wall_timer(... publishStatus ...);
```

10 Hz 기대 → gap = **150 ms** (1.5× 주기). 도착 간격이 150 ms 초과면 `drop_recent = true`.

---

## StreamStats — Hz·drop 알고리즘

```120:157:ros2-4cam/src/fusion_sync_monitor_node.cpp
  void updateStreamStats(StreamStats & stats, const rclcpp::Time & stamp, double drop_gap_ms)
  {
    ...
      if (gap_ms > static_cast<int64_t>(drop_gap_ms) && stats.total_count > 0) {
        stats.drop_recent = true;
      }
    ...
    // 1초 sliding window → EMA hz
    stats.hz = (stats.hz <= 0.0) ? window_hz : (alpha * window_hz + (1.0 - alpha) * stats.hz);
```

| 필드 | 의미 |
|------|------|
| `drop_recent` | **직전 1 Hz tick 사이**에 gap 초과가 한 번이라도 있었으면 true |
| `hz` | 최근 ~1초 arrival 기반 EMA (α=0.3) |
| `last_stamp` | 메시지 header stamp (cam은 offset 적용 후) |

**중요:** drop은 header stamp gap이 아니라 **메시지 도착(arrival) 간격**입니다. [03-sensor-to-monitor.md](03-sensor-to-monitor.md) “Hz 10인데 drop 많음” 현상의 코드 근거.

---

## cam–lidar Δt — nearest + fold + median

```mermaid
sequenceDiagram
  participant Cam as onCamera
  participant Lid as onLidar
  participant Rec as recordNearestDelta
  participant Pub as publishStatus

  Lid->>Lid: lidar_stamp_ns_.push_back
  Cam->>Cam: adjustedCameraStamp
  Cam->>Rec: nearest lidar stamp
  Rec->>Rec: foldDeltaMs 100ms period
  Rec->>Rec: recent_nearest_delta_ms_ deque
  Pub->>Pub: medianNearestDeltaMs if samples>=5
  Pub->>Pub: delta_vs_baseline = delta - baseline
  Pub->>Pub: sync_ok if abs(delta_vs_baseline) <= tol
```

| 함수 | 줄 | 역할 |
|------|-----|------|
| `adjustedCameraStamp` | L160–168 | `camera_stamp_offset_sec` (+34.465s) |
| `nearestLidarStampNs` | L176–191 | cam stamp에 가장 가까운 lidar stamp |
| `foldDeltaMs` | L194–207 | 100 ms 주기 fold (wrap 보정) |
| `recordNearestDelta` | L215–232 | plausible delta만 deque에 저장 |
| `medianNearestDeltaMs` | L235–246 | 최근 10개 median → `cam_lidar_delta_ms` |

---

## publishStatus — SyncStatus 필드 매핑

```291:379:ros2-4cam/src/fusion_sync_monitor_node.cpp
  void publishStatus()
  {
    msg.camera_hz = static_cast<float>(cam_.hz);
    ...
    msg.camera_drop = cam_.drop_recent;
    msg.lidar_drop = lidar_.drop_recent;
    cam_.drop_recent = false;
    lidar_.drop_recent = false;
    msg.sync_ok = enough_delta_samples && msg.camera_ok && msg.lidar_ok &&
      (std::abs(msg.delta_vs_baseline_ms) <= baseline_tol_ms_);
    pub_->publish(msg);
  }
```

| SyncStatus 필드 | 소스 |
|-----------------|------|
| `camera_hz` / `lidar_hz` | `StreamStats.hz` |
| `camera_drop` / `lidar_drop` | tick 동안 `drop_recent` (publish 후 리셋) |
| `cam_lidar_delta_ms` | median 또는 fallback single pair |
| `baseline_delta_ms` | launch 파라미터 (3.117) |
| `delta_vs_baseline_ms` | delta − baseline |
| `sync_ok` | Hz OK + delta 샘플 ≥5 + baseline tol |
| `camera_ok` / `lidar_ok` | !stale && hz ≥ min (8 Hz) |
| `note` | `camera_stale`, `delta_warming_up`, `delta_off_baseline` 등 |

메시지 정의: [SyncStatus.msg](../../ros2-4cam/msg/SyncStatus.msg)

---

## 콜백 진입점 요약

```249:264:ros2-4cam/src/fusion_sync_monitor_node.cpp
  void onCamera(const sensor_msgs::msg::Image::SharedPtr msg)
  {
    const rclcpp::Time adj = adjustedCameraStamp(msg);
    updateStreamStats(cam_, adj, cam_drop_gap_ms_);
    recordNearestDelta(adj);
  }

  void onLidar(const sensor_msgs::msg::PointCloud2::SharedPtr msg)
  {
    const rclcpp::Time stamp(msg->header.stamp);
    updateStreamStats(lidar_, stamp, lidar_drop_gap_ms_);
    lidar_stamp_ns_.push_back(stampNs(stamp));
```

---

## 수정 포인트 (태그)

| 목표 | 수정 위치 | 태그 |
|------|-----------|------|
| drop 민감도 완화 | `expected_*_hz` 또는 gap 1.5× 계수 | launch / cpp |
| baseline Δt | `baseline_delta_ms` launch | env |
| cam stamp offset | `camera_stamp_offset_sec` | launch |
| 카메라 FPS/해상도 | `cameras.yaml` + `CameraManager` | yaml / cpp |
| sync_ok tol | `baseline_tol_ms` | launch |

빌드: `ros2-4cam/ros2_ws`에서 `colcon build --packages-select ros2_camera`.

---

## 다음

[11-web-app-pipeline.md](11-web-app-pipeline.md) — `app.py`가 `/fusion/sync_status`를 JSON으로 노출하는 경로

# 11 — Web App Pipeline (Python)

**읽는 시간:** 45분 · **선행:** [10-camera-sync-monitor.md](10-camera-sync-monitor.md), [04-web-fusion-ui.md](04-web-fusion-ui.md) · **목표:** **단일 프로세스** 안에서 ROS 구독·worker·Flask가 어떻게 나뉘는지 시퀀스로 추적

---

## 프로세스 아키텍처

`app.py` 하나에 **ROS node + Flask HTTP**가 공존합니다.

```mermaid
flowchart TB
  subgraph mainThread [Main thread]
    Flask[Flask app.run threaded=True]
  end
  subgraph rosThread [Daemon thread spin_ros]
    Spin[rclpy.spin WebDashboardNode]
  end
  subgraph workers [Daemon worker threads]
    BEV[_lidar_bev_worker]
    Proj[_projection_worker]
  end
  subgraph globals [Module globals + locks]
    CamImg[camera_images dict]
    BEVJpeg[lidar_only_jpeg]
    SyncData[sync_status_data]
  end

  Spin --> CamImg
  Spin --> BEV
  Spin --> Proj
  BEV --> BEVJpeg
  Spin --> SyncData
  Flask --> CamImg
  Flask --> BEVJpeg
  Flask --> SyncData
```

| 스레드 | 진입 | 역할 |
|--------|------|------|
| Main | `main()` → `app.run()` | HTTP: MJPEG, `/api/*`, `/fusion` |
| `spin_ros` | L646–658 | ROS subscription 콜백 |
| `_lidar_bev_worker` | `_schedule_lidar_bev` | BEV numpy → JPEG |
| `_projection_worker` | `_schedule_projection_jpeg` | live overlay JPEG |

---

## main() 기동 시퀀스

```mermaid
sequenceDiagram
  participant Main as main
  participant Node as WebDashboardNode
  participant Spin as spin_ros thread
  participant Flask as Flask

  Main->>Main: parse args / projection_engine?
  Main->>Node: rclpy.init + WebDashboardNode(...)
  Main->>Spin: threading.Thread spin_ros.start
  Spin->>Spin: rclpy.spin(node)
  Main->>Flask: app.run host 0.0.0.0
  Note over Spin,Flask: 병렬 실행
```

fusion demo CLI (launch에서 전달):

```142:152:ros2-4cam/launch/fusion_nuvo_demo.launch.py
        cmd=[
            "python3", web_app,
            "--fusion-mode",
            "--lidar-preview",
            "--port", LaunchConfiguration("web_port"),
            "--camera0-topic", LaunchConfiguration("camera0_image_topic"),
            ...
        ],
```

---

## WebDashboardNode — 구독 설계

```99:160:ros2-4cam/web_dashboard/app.py
        qos_profile = QoSProfile(
            depth=10,
            reliability=ReliabilityPolicy.BEST_EFFORT,
            ...
        )
        # fusion: camera0 only
        ...
        if subscribe_sync:
            self.sync_sub = self.create_subscription(
                SyncStatus, '/fusion/sync_status', self.sync_status_callback, 10)
        if self.lidar_preview or self.live_projection:
            self.lidar_sub = self.create_subscription(
                PointCloud2, lidar_topic, self.lidar_callback, lidar_qos)
```

| 구독 | fusion demo | 콜백 |
|------|-------------|------|
| `/camera0/image_raw` | ✓ | `image_callback` |
| `/fusion/sync_status` | ✓ | `sync_status_callback` |
| `/rslidar_points` | ✓ (preview) | `lidar_callback` |
| `/performance/metrics` | ✗ | — |

§4 env (생성자 L80–86): `MJPEG_QUALITY`, `LIDAR_BEV_MAX_POINTS`, `MJPEG_SLEEP_SEC`, `BEV_JPEG_QUALITY`.

---

## Live BEV 시퀀스

```mermaid
sequenceDiagram
  participant Lidar as /rslidar_points
  participant CB as lidar_callback
  participant Sched as _schedule_lidar_bev
  participant Worker as _lidar_bev_worker
  participant Viz as lidar_viz.render_bev
  participant HTTP as GET /api/lidar_frame.jpg
  participant UI as fusion_sync.html poll

  Lidar->>CB: PointCloud2
  CB->>CB: projection_core.cloud_xyz_from_pointcloud2
  CB->>Sched: pts.copy if not busy
  Sched->>Worker: daemon Thread
  Worker->>Viz: subsample + FOV crop + draw
  Worker->>Worker: cv2.imencode JPEG
  Worker->>Worker: lidar_only_jpeg global
  UI->>HTTP: every BEV_POLL_MS
  HTTP->>UI: image/jpeg
```

### 핵심 코드

```181:221:ros2-4cam/web_dashboard/app.py
    def lidar_callback(self, msg):
        ...
            pts = cloud_xyz_from_pointcloud2(msg, max_points=self._lidar_max_points)
            ...
                self._schedule_lidar_bev(pts)

    def _lidar_bev_worker(self, pts):
        ...
            img = render_bev(pts, width=640, height=480, max_points=self._lidar_max_points ...)
            _, buffer = cv2.imencode('.jpg', img, ...)
            with lidar_only_lock:
                lidar_only_jpeg = buffer.tobytes()
```

**Busy drop:** `_lidar_viz_busy`가 true면 새 BEV 작업 스킵 → LiDAR 10 Hz 대비 BEV는 worker 처리량에 맞춤.

### lidar_viz · lidar_fov

| 모듈 | 함수 | 역할 |
|------|------|------|
| [lidar_fov.py](../../ros2-4cam/web_dashboard/lidar_fov.py) | `subsample_points`, `crop_xyz` | FOV·25k cap |
| [lidar_viz.py](../../ros2-4cam/web_dashboard/lidar_viz.py) | `render_bev` | top-down RGB by height |

FOV 기본: X 0–12 m, Y ±6 m, Z −0.5–3 m (`lidar_fov.py` L7–10).

---

## Camera MJPEG 시퀀스

```mermaid
sequenceDiagram
  participant Cam as /camera0/image_raw
  participant CB as image_callback
  participant Dict as camera_images
  participant Gen as generate_frames
  participant Route as /video_feed/0

  Cam->>CB: Image
  CB->>CB: cv_bridge + resize max 640w
  CB->>CB: cv2.imencode JPEG
  CB->>Dict: camera_images[0]
  Route->>Gen: Response stream
  loop MJPEG
    Gen->>Dict: read latest JPEG
    Gen->>Gen: sleep MJPEG_SLEEP_SEC
  end
```

```280:312:ros2-4cam/web_dashboard/app.py
    def image_callback(self, msg, camera_id):
        cv_image = bridge.imgmsg_to_cv2(msg, 'bgr8')
        ...
        _, buffer = cv2.imencode('.jpg', cv_image, [cv2.IMWRITE_JPEG_QUALITY, self._jpeg_quality])
        camera_images[camera_id] = buffer.tobytes()
```

**CPU 병목:** `image_callback`(매 프레임 JPEG) + `_lidar_bev_worker`(BEV) + `generate_frames` poll. Track 1 [06-performance-wbs4.md](06-performance-wbs4.md) 실측 ~101% CPU.

---

## Sync status — ROS → JSON

```256:278:ros2-4cam/web_dashboard/app.py
    def sync_status_callback(self, msg):
        sync_status_data = {
            'camera_hz': float(msg.camera_hz),
            ...
            'lidar_drop': bool(msg.lidar_drop),
            'overall_ok': bool(msg.camera_ok and msg.lidar_ok and msg.sync_ok and msg.gps_ok),
            'updated_at': time.time(),
        }
```

```473:483:ros2-4cam/web_dashboard/app.py
@app.route('/api/sync_status')
def get_sync_status():
    ...
    if time.time() - data.get('updated_at', 0) > stale_sec:
        data['overall_ok'] = False
        data['note'] = (data.get('note') or '') + ' api_stale'
```

브라우저 `/fusion`은 JS가 `/api/sync_status`를 주기 poll → 초록/빨강 UI.

---

## Live projection (기본 OFF)

`live_projection:=true` + extrinsics/calib 있을 때만:

```223:254:ros2-4cam/web_dashboard/app.py
    def _projection_worker(self, cv_image):
        ...
                overlay = self.projection_engine.render(cv_image, pts)
```

| 모드 | 엔진 | 출력 |
|------|------|------|
| BEV only | `lidar_viz` | `/api/lidar_frame.jpg` |
| Live overlay | [projection_core.py](../../ros2-4cam/web_dashboard/projection_core.py) `ProjectionEngine` | `/api/projection_frame.jpg` |
| Offline MP4 | `project_lidar_to_image.py` | `/api/projection` + `/projection/demo.mp4` |

NUVO demo 기본: `live_projection:=false`, bag에서 만든 MP4 embed.

---

## HTTP 라우트 맵 (fusion 관련)

| Route | Handler | 데이터 소스 |
|-------|---------|-------------|
| `/fusion` | `fusion_sync_page` | HTML template |
| `/video_feed/0` | `video_feed` | `camera_images[0]` MJPEG |
| `/api/lidar_frame.jpg` | `lidar_frame_jpg` | `lidar_only_jpeg` |
| `/api/sync_status` | `get_sync_status` | `sync_status_data` |
| `/api/fusion_config` | `get_fusion_config` | env 읽기 |
| `/api/projection` | `get_projection` | `projection_mp4_path` + gate JSON |
| `/projection/demo.mp4` | `projection_demo_mp4` | 파일 send_file |

---

## 튜닝 env (launch → process)

| env | 기본 | 영향 함수 |
|-----|------|-----------|
| `LIDAR_BEV_MAX_POINTS` | 25000 | `lidar_callback`, `render_bev` |
| `BEV_POLL_MS` | 200 | frontend poll ( `/api/fusion_config`) |
| `MJPEG_QUALITY` | 60 | `image_callback` |
| `MJPEG_SLEEP_SEC` | 0.05 | MJPEG rate cap (~10 Hz) |
| `LIDAR_QOS_BEST_EFFORT` | 1 | lidar QoS |

태그: `[python]` — colcon 불필요, **install app.py sync** 주의.

---

## 다음

[12-projection-gates-scripts.md](12-projection-gates-scripts.md) — offline `project_lidar_to_image.py` · profile/gate 스크립트

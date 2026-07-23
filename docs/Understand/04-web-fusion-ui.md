# 04 — Web Fusion UI (Flask `/fusion`)

**읽는 시간:** 20분 · **선행:** [03-sensor-to-monitor.md](03-sensor-to-monitor.md) · **목표:** Web CPU 병목과 live/offline 경로를 구분할 수 있다

---

## Web 데이터 경로

```mermaid
flowchart LR
  LidarTopic["/rslidar_points"] --> AppPy[app.py lidar_callback]
  AppPy --> BEV[lidar_viz.render_bev]
  BEV --> ApiJpg["/api/lidar_frame.jpg"]
  CamTopic["/camera0/image_raw"] --> Mjpeg["/video_feed/0 MJPEG"]
  SyncTopic["/fusion/sync_status"] --> ApiSync["/api/sync_status"]
  Mp4File["demo.mp4"] --> ApiProj["/api/projection"]
```

---

## `app.py` 구조 `[python]`

| 구성 | 역할 |
|------|------|
| ROS node + Flask | `rclpy` 구독 + HTTP 서버 동시 |
| `image_callback` | cam JPEG 버퍼 → MJPEG |
| `lidar_callback` | PointCloud2 → BEV worker 스레드 |
| `sync_status_callback` | `/api/sync_status` JSON 캐시 |
| `generate_frames` | MJPEG stream (~10 Hz, `MJPEG_SLEEP_SEC`) |

**병목:** `lidar_callback` + BEV render — LiDAR **~10Hz**마다 server-side CPU (탭 poll과 무관)

---

## HTTP 엔드포인트

| URL | 용도 |
|-----|------|
| `/fusion` | HTML ([`fusion_sync.html`](../../ros2-4cam/web_dashboard/templates/fusion_sync.html)) |
| `/video_feed/0` | 상단 MJPEG |
| `/api/sync_status` | sync 패널 (JS 1 Hz poll) |
| `/api/lidar_frame.jpg` | BEV JPEG |
| `/api/projection` | MP4 메타 (duration, skip_ratio) |
| `/projection/demo.mp4` | MP4 파일 서빙 |
| `/api/fusion_config` | `bev_poll_ms`, env 요약 |

---

## 브라우저 poll vs 서버 render

| 설정 | 영향 |
|------|------|
| `BEV_POLL_MS` (200) | **브라우저** BEV 요청 간격만 |
| `lidar_preview:=true` | **서버** LiDAR마다 BEV render (~10Hz) |
| `/fusion` 탭 닫기 | MJPEG client 제거 → **CPU 큰 폭↓** |
| `launch_web:=false` | Web 전체 off |

---

## env 튜닝 (§4) `[env]`

| env | 기본 | 효과 |
|-----|------|------|
| `LIDAR_BEV_MAX_POINTS` | 25000 | BEV 점 수 ↓ → CPU↓ |
| `MJPEG_QUALITY` | 60 | JPEG CPU·화질 |
| `MJPEG_SLEEP_SEC` | 0.05 | MJPEG cap ~10Hz |
| `LIDAR_QOS_BEST_EFFORT` | 1 | LiDAR 구독 BE |
| `LIVE_PROJECTION` | 0 | live overlay off |

시연/측정 preset: [runbook B-4](../fusion-nuvo-demo-runbook.md)

---

## live vs offline

| 모드 | flag | 데이터 |
|------|------|--------|
| BEV live | `lidar_preview:=true` | `/rslidar_points` |
| cam overlay live | `live_projection:=true` | cam + lidar (`projection_core`) |
| MP4 탭 | `projection_mp4:=...` | **offline** bag 투영 파일 |

2주차·§4 기본: **BEV live + MP4 offline**, live overlay **off**

---

## CPU 확인

```bash
ps -eo pcpu,pid,comm --sort=-pcpu | head -5
# python3 app.py 가 80~100% 이면 Web BEV/MJPEG 병목
```

---

## 정본 링크

- Web Pass: [verify.md §7](../fusion-vendor-pack/verify.md)

---

## 다음에 읽을 소스 (3개)

1. [`ros2-4cam/web_dashboard/app.py`](../../ros2-4cam/web_dashboard/app.py) — `lidar_callback`, `generate_frames`
2. [`ros2-4cam/web_dashboard/lidar_viz.py`](../../ros2-4cam/web_dashboard/lidar_viz.py)
3. [`ros2-4cam/web_dashboard/projection_core.py`](../../ros2-4cam/web_dashboard/projection_core.py)

**다음 문서:** [05-bag-and-projection.md](05-bag-and-projection.md)

# 03 — Sensor to Monitor (센서 → sync_status)

**읽는 시간:** 30분 · **선행:** [02-boot-and-launch.md](02-boot-and-launch.md), [00-glossary.md](00-glossary.md) · **목표:** Hz는 10인데 drop이 많을 수 있는 이유를 설명할 수 있다

---

## 데이터 흐름

```mermaid
sequenceDiagram
  participant Cam as multi_camera
  participant Lid as rslidar_sdk
  participant Off as stamp_offset
  participant Mon as fusion_sync_monitor
  participant Web as app.py

  loop 10Hz
    Cam->>Mon: /camera0/image_raw
    Cam->>Off: image_raw
    Off->>Off: stamp + 34.465ms
    Lid->>Mon: /rslidar_points
  end
  loop 1Hz
    Mon->>Mon: publish SyncStatus
    Mon->>Web: /fusion/sync_status
    Web->>Web: /api/sync_status
  end
```

---

## monitor가 보는 토픽

| 입력 | 토픽 | monitor 용도 |
|------|------|--------------|
| Camera | `/camera0/image_raw` (기본) | Hz, drop, stamp |
| LiDAR | `/rslidar_points` | Hz, drop, stamp |
| GPS | `/gps/fix` | Hz (실내 `check_gps:=false` → skip) |

launch: `monitor_camera_topic`, `camera_stamp_offset_sec`, `baseline_delta_ms`

---

## `SyncStatus` 출력 필드

[`SyncStatus.msg`](../../ros2-4cam/msg/SyncStatus.msg) — Web·프로파일이 읽는 핵심:

| 필드 | 의미 |
|------|------|
| `camera_hz`, `lidar_hz` | 1초 창 EWMA |
| `cam_lidar_delta_ms` | cam_adj_stamp − lidar_stamp |
| `delta_vs_baseline_ms` | Δt − baseline (3.117 ms) |
| `camera_drop`, `lidar_drop` | **최근 1초 창**에서 gap 초과 |
| `sync_ok` | OK 플래그 종합 |

---

## drop 정의 (중요) `[cpp+colcon]`

[`fusion_sync_monitor_node.cpp`](../../ros2-4cam/src/fusion_sync_monitor_node.cpp):

- 기대 주기: cam/lidar **10 Hz** → gap 임계 **1.5 × 100ms = 150ms**
- 연속 메시지 **도착 간격**이 150ms 초과 → `drop_recent = true`
- 1 Hz publish 시점에 flag 노출 후 **리셋**

**주의:** `lidar_hz ≈ 10`이어도 **간헐적 150ms gap**이면 `lidar_drop: true` 가능.  
→ WBS `drop_ratio` 12% vs 실사용 `sync_ok: true` 공존.

---

## stamp offset (+34.465 ms)

| 경로 | stamp |
|------|-------|
| monitor (기본) | raw `/camera0/image_raw` + launch `camera_stamp_offset_sec` |
| bag | `/camera0/image_raw_stamp_adj` (node가 +34.465s) |

정본: [STAMP_OFFSET_CALIB.md](../../dev/tsync-lab/STAMP_OFFSET_CALIB.md)

---

## 카메라 파이프 `[config]`

[`cameras.yaml`](../../ros2-4cam/config/cameras.yaml):

- 캡처 1920×1536 → **scale 640×368** (CPU OpenCV resize on x86)
- `use_opencv_capture: true` — x86 GMSL 호환

---

## LiDAR·FOV (§4) `[python]`

[`lidar_fov.py`](../../ros2-4cam/web_dashboard/lidar_fov.py) — BEV·projection 공유:

- FOV: x 0–12m, y ±6m, z −0.5~3m
- `subsample_points` — max 25k (stride, voxel 아님)

---

## 확인 명령

```bash
# 1 Hz sync
ros2 topic hz /fusion/sync_status

# 한 샘플
curl -s http://127.0.0.1:8080/api/sync_status | python3 -m json.tool
```

---

## 정본 링크

- [fusion-launch-topic-spec.md](../fusion-launch-topic-spec.md)
- drop·프로파일: [06-performance-wbs4.md](06-performance-wbs4.md)

---

## 다음에 읽을 소스 (3개)

1. [`ros2-4cam/src/fusion_sync_monitor_node.cpp`](../../ros2-4cam/src/fusion_sync_monitor_node.cpp) — L60–63, L120–130, publish
2. [`ros2-4cam/config/extrinsics.yaml`](../../ros2-4cam/config/extrinsics.yaml)
3. [`ros2-4cam/web_dashboard/lidar_fov.py`](../../ros2-4cam/web_dashboard/lidar_fov.py)

**다음 문서:** [04-web-fusion-ui.md](04-web-fusion-ui.md)

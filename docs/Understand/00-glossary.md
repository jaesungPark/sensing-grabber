# 00 — 용어집

**읽는 시간:** 10분 · **선행:** 없음 · **목표:** 문서·로그·JSON 필드 이름을 읽을 수 있다

---

## 기동·구조

| 용어 | 설명 |
|------|------|
| **Step 0** | HW bootstrap — CCG3 드라이버, PCIe init, (선택) PTP. `nuvo_hw_bootstrap.sh` |
| **Step 1** | ROS + Web 한 번 기동 — `start_fusion_demo.sh` → `fusion_nuvo_demo.launch.py` |
| **fusion_nuvo_demo** | NUVO 데모 **정본 launch** — spatial + stamp offset + monitor + web |
| **ROS_DOMAIN_ID** | DDS 도메인 (기본 `0`). 다른 PC와 격리 |

---

## 센서·토픽

| 용어 | 토픽 / 노드 |
|------|-------------|
| **camera0** | `/camera0/image_raw` — `multi_camera_publisher` |
| **stamp_adj** | `/camera0/image_raw_stamp_adj` — cam stamp +34.465ms 보정 (bag용) |
| **LiDAR** | `/rslidar_points` — `rslidar_sdk_node` |
| **GPS** | `/gps/fix` — `gps_bridge` (gpsd) 또는 serial GGA |
| **spatial fusion** | `/localization/gps_pose`, `/rslidar_points_map` — ENU·map cloud |
| **sync_status** | `/fusion/sync_status` — 1 Hz, `SyncStatus` msg |

---

## Web·시각화

| 용어 | 설명 |
|------|------|
| **MJPEG** | 상단 live 카메라 스트림 — `/video_feed/0` |
| **BEV** | Bird's-Eye View — LiDAR 위에서 본 2D 맵 (`lidar_viz.render_bev`) |
| **live_projection** | cam+LiDAR 실시간 overlay (기본 **off**, extrinsic OK 후) |
| **lidar_preview** | BEV 탭 live 갱신 (기본 **on**) |
| **MP4 탭** | bag에서 만든 offline 투영 영상 — `docs/reports/projection/demo.mp4` |

---

## 동기화·성능

| 용어 | 설명 |
|------|------|
| **cam_lidar_delta_ms** | cam stamp − lidar stamp (ms) |
| **baseline_delta_ms** | bag에서 구한 기준 Δt (기본 ~3.117 ms) |
| **delta_vs_baseline_ms** | live Δt − baseline |
| **camera_drop / lidar_drop** | monitor: **메시지 간격 > 1.5×주기** 이면 true (1초 창) |
| **drop_ratio** | 프로파일: `(cam_drop + lidar_drop) / (2×samples)` — WBS 목표 **< 1%** |
| **sync_ok** | cam/lidar/gps OK + Δt baseline 허용 범위 |

---

## bag·gate

| 용어 | 설명 |
|------|------|
| **bag** | rosbag2 녹화 — `record_fusion_bag.sh` |
| **projection gate** | `run_wbs_s2_projection_gate.sh` — skip_ratio, MP4 존재 |
| **bag gate** | `check_fusion_bag_gate.py` — 필수 토픽·count |
| **s4_week3_gate** | §4 통합 — profile + projection + bag |
| **skip_ratio** | bag 투영 시 cam–lidar 쌍 매칭 실패 비율 |

---

## 설정 파일

| 파일 | 내용 |
|------|------|
| `cameras.yaml` | 해상도 640×368, OpenCV capture |
| `extrinsics.yaml` | base_link ↔ lidar/camera/GPS |
| `camera0_calibration.yaml` | camera intrinsics |
| `spatial_fusion.yaml` | GPS ENU fusion |

---

## 다음에 읽을 소스 (3개)

1. [`ros2-4cam/msg/SyncStatus.msg`](../../ros2-4cam/msg/SyncStatus.msg)
2. [`docs/fusion-launch-topic-spec.md`](../fusion-launch-topic-spec.md)
3. [`dev/tsync-lab/STAMP_OFFSET_CALIB.md`](../../dev/tsync-lab/STAMP_OFFSET_CALIB.md)

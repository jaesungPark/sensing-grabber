# 01 — Big Picture (시스템 1장)

**읽는 시간:** 15분 · **선행:** [README.md](README.md) · **목표:** repo 안에서 fusion 데모가 차지하는 위치를 설명할 수 있다

---

## 한 줄 요약

**GMSL 카메라 + RoboSense LiDAR + GPS**를 같은 시간·공간 기준으로 맞추고, **1 Hz monitor**로 상태를 보고, **Web `/fusion`**으로 시연한다. offline **bag → MP4** 투영은 live와 별도 파이프다.

---

## repo 안 위치

```
sensing-grabber/
├── dev/fusion-ui/scripts/     ← 진입·gate (start_fusion_demo.sh)
├── dev/tsync-lab/scripts/     ← bag·투영·WS source
├── ros2-4cam/                 ← 카메라 ROS + Web + monitor
├── robosense_ws/              ← LiDAR SDK + spatial_fusion
├── CoaxCapture-CCG3-main/     ← GMSL HW 드라이버
└── docs/                      ← runbook, Understand, reports
```

---

## 시스템 구성도

```mermaid
flowchart TB
  subgraph hw [Step0 HW]
    Bootstrap[nuvo_hw_bootstrap.sh]
  end
  subgraph ros [Step1 ROS]
    Launch[fusion_nuvo_demo.launch.py]
    Cam[multi_camera_publisher]
    Lidar[rslidar_sdk_node]
    Gps[gps_bridge]
    Spatial[gps_enu_fusion + static_tf]
    Stamp[stamp_offset_image_node]
    Mon[fusion_sync_monitor_node]
    Web[app.py Flask]
  end
  subgraph verify [검증 산출]
    SyncTopic["/fusion/sync_status"]
    UI["/fusion Web"]
    Reports["docs/reports/*.json"]
  end
  Bootstrap --> Launch
  Launch --> Cam & Lidar & Gps & Spatial & Stamp & Mon & Web
  Mon --> SyncTopic --> Web --> UI
```

---

## 3개 축 (시간 · 공간 · 표현)

| 축 | 무엇을 맞추나 | 대표 산출 |
|----|-------------|-----------|
| **시간** | cam / lidar / GPS stamp, PTP, +34ms offset | `cam_lidar_delta_ms`, baseline |
| **공간** | extrinsic, TF, ENU map | `extrinsics.yaml`, `/rslidar_points_map` |
| **표현** | Web live + offline MP4 | `/fusion`, `demo.mp4` |

상세: [fusion-vendor-pack/architecture.md](../fusion-vendor-pack/architecture.md) (요약) · 정본은 [GPS-PPS-chrony-PTP-fusion-guide.md](../GPS-PPS-chrony-PTP-fusion-guide.md), [spatial-fusion-guide.md](../spatial-fusion-guide.md)

---

## WBS와 코드 매핑 (개발 주차)

| WBS | 주제 | Understand |
|-----|------|------------|
| §3 | Sync monitor + Web | [03](03-sensor-to-monitor.md), [04](04-web-fusion-ui.md) |
| §4 | 성능·튜닝 | [06](06-performance-wbs4.md) |
| §2 | bag·투영 | [05](05-bag-and-projection.md) |

---

## `/fusion` 화면 구성

| 영역 | 데이터 소스 |
|------|-------------|
| 상단 MJPEG | `/camera0/image_raw` |
| sync 패널 | `/fusion/sync_status` → `/api/sync_status` |
| BEV 탭 | `/rslidar_points` → server render → `/api/lidar_frame.jpg` |
| MP4 탭 | `docs/reports/projection/demo.mp4` (offline) |

---

## 정본 링크

- 실행·Pass: [fusion-nuvo-demo-runbook.md](../fusion-nuvo-demo-runbook.md)
- 토픽·TF: [fusion-launch-topic-spec.md](../fusion-launch-topic-spec.md)

---

## 다음에 읽을 소스 (3개)

1. [`dev/fusion-ui/scripts/start_fusion_demo.sh`](../../dev/fusion-ui/scripts/start_fusion_demo.sh)
2. [`ros2-4cam/launch/fusion_nuvo_demo.launch.py`](../../ros2-4cam/launch/fusion_nuvo_demo.launch.py)
3. [`ros2-4cam/web_dashboard/templates/fusion_sync.html`](../../ros2-4cam/web_dashboard/templates/fusion_sync.html)

**다음 문서:** [02-boot-and-launch.md](02-boot-and-launch.md)

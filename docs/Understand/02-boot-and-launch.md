# 02 — Boot and Launch (Step 0 / Step 1)

**읽는 시간:** 15분 · **선행:** [01-big-picture.md](01-big-picture.md) · **목표:** demo를 켤 때 어떤 프로세스가 올라오는지 순서대로 말할 수 있다

---

## Step 0 → Step 1 시퀀스

```mermaid
sequenceDiagram
  participant User
  participant HW as nuvo_hw_bootstrap.sh
  participant V4L2 as v4l2-ctl
  participant Start as start_fusion_demo.sh
  participant Launch as fusion_nuvo_demo.launch.py

  User->>HW: sudo Step0 (1회 per boot)
  HW->>HW: load_modules + pcie_init + PTP
  User->>V4L2: stream-count=5 (선택 확인)
  User->>Start: Step1
  Start->>Start: release_camera_devices
  Start->>Launch: ros2 launch fusion_nuvo_demo
  Launch->>Launch: spatial + stamp + monitor + web
```

---

## Step 0 — HW bootstrap `[sudo]`

```bash
sudo ~/works/sensing-grabber/dev/fusion-ui/scripts/nuvo_hw_bootstrap.sh --ptp enp0s31f6 P2P
```

| 동작 | 목적 |
|------|------|
| CCG3 `load_modules.sh` | GMSL 카메라 드라이버 |
| `pcie_init_card0.sh` | PCIe 링크·FSync |
| PTP master (선택) | 호스트·카메라 시간 기준 |

**주의:** `multi_camera` / demo **실행 중 `pcie_init` 금지** (`/dev/video*` busy)

---

## Step 1 — `start_fusion_demo.sh`

| 단계 | 내용 |
|------|------|
| preflight | `release_camera_devices.sh --kill`, FastDDS shm 정리 |
| launch | `ros2 launch ros2_camera fusion_nuvo_demo.launch.py` |
| (선택) `--verify` | `verify_fusion_topics.sh` + smoke |

WS source: `dev/tsync-lab/scripts/source_fusion_ws.bash` (launch 내부 또는 사전)

---

## `fusion_nuvo_demo.launch.py` 트리

```mermaid
flowchart TD
  Root[fusion_nuvo_demo.launch.py]
  Root --> FS[fusion_spatial.launch.py]
  Root --> SO[stamp_offset_image_node]
  Root --> MON[fusion_sync_monitor.launch.py]
  Root --> WEB[ExecuteProcess app.py]

  FS --> Cam[multi_camera_publisher]
  FS --> Lid[rslidar_sdk]
  FS --> Gps[gps_bridge]
  FS --> TF[static_tf]
  FS --> SF[gps_enu_fusion]
```

| 구성 | launch 인자 (기본) | 끄기 |
|------|-------------------|------|
| spatial stack | `params_file=cameras.yaml` | `launch_camera:=false` 등 |
| stamp offset | `stamp_offset_sec=0.034465` | `launch_stamp_offset:=false` |
| sync monitor | `baseline_delta_ms=3.117` | `launch_monitor:=false` |
| Web | port 8080, `lidar_preview:=true` | `launch_web:=false` |
| live overlay | `live_projection:=false` | `live_projection:=true` |

---

## Web 기동 시 env (§4 기본) `[env]`

launch가 `app.py`에 넘기는 env ([`fusion_nuvo_demo.launch.py`](../../ros2-4cam/launch/fusion_nuvo_demo.launch.py) L160–166):

| env | 기본 |
|-----|------|
| `LIDAR_BEV_MAX_POINTS` | 25000 |
| `BEV_POLL_MS` | 200 |
| `MJPEG_QUALITY` | 60 |
| `MJPEG_SLEEP_SEC` | 0.05 |
| `LIDAR_QOS_BEST_EFFORT` | 1 |

시연/측정 preset: runbook [B-4](../fusion-nuvo-demo-runbook.md)

---

## 실습 (5분, demo 없이)

```bash
grep -E "IncludeLaunchDescription|ExecuteProcess|Node" \
  ~/works/sensing-grabber/ros2-4cam/launch/fusion_nuvo_demo.launch.py
```

---

## 정본 링크

- [fusion-nuvo-demo-runbook.md § Step 0/1](../fusion-nuvo-demo-runbook.md)

---

## 다음에 읽을 소스 (3개)

1. [`ros2-4cam/launch/fusion_spatial.launch.py`](../../ros2-4cam/launch/fusion_spatial.launch.py)
2. [`ros2-4cam/launch/fusion_sync_monitor.launch.py`](../../ros2-4cam/launch/fusion_sync_monitor.launch.py)
3. [`robosense_ws/src/timestamp_recorder/`](../../robosense_ws/src/timestamp_recorder/) — stamp_offset_image_node

**다음 문서:** [03-sensor-to-monitor.md](03-sensor-to-monitor.md)

# 09 — Launch & Shell Orchestration

**읽는 시간:** 30분 · **선행:** [08-core-source-roadmap.md](08-core-source-roadmap.md), [02-boot-and-launch.md](02-boot-and-launch.md) · **목표:** Step 1이 **어떤 순서로 어떤 바이너리**를 띄우는지 소스로 추적

launch 파일은 **조합(composition)만** 담당합니다. drop 계산·BEV 렌더·bag 투영 로직은 각 node/python에 있습니다.

---

## Step 1 시퀀스 (shell → launch)

```mermaid
sequenceDiagram
  participant User
  participant Start as start_fusion_demo.sh
  participant Source as source_fusion_ws.bash
  participant Ros2 as ros2 launch
  participant Spatial as fusion_spatial
  participant Stamp as stamp_offset_node
  participant Mon as fusion_sync_monitor
  participant Web as app.py

  User->>Start: ./start_fusion_demo.sh
  Start->>Start: v4l2 busy / monitor 중복 검사
  Start->>Source: source workspace
  Start->>Ros2: fusion_nuvo_demo.launch.py
  Ros2->>Spatial: IncludeLaunchDescription
  Ros2->>Stamp: Node (If launch_stamp_offset)
  Ros2->>Mon: Include monitor launch
  Ros2->>Web: ExecuteProcess (If launch_web)
  Note over Spatial,Web: Spatial 내부: cam, lidar, gps, tf, spatial_fusion
```

### start_fusion_demo.sh — 읽을 줄

| 줄 | 역할 |
|----|------|
| L45–48 | `source_fusion_ws.bash` — overlay WS |
| L55–65 | `/dev/video0` 점유 검사 |
| L67–77 | `fusion_sync_monitor_node` 중복 기동 방지 |
| L80–81 | **정상 경로:** `exec ros2 launch ...` (포그라운드) |

```80:81:dev/fusion-ui/scripts/start_fusion_demo.sh
if [[ "${VERIFY_MODE}" -eq 0 ]]; then
  exec ros2 launch ros2_camera fusion_nuvo_demo.launch.py "${LAUNCH_ARGS[@]}"
```

`--verify` 모드(L84–111)는 백그라운드 launch + smoke 후 종료 — 운영 기동과 다릅니다.

---

## fusion_nuvo_demo.launch.py — 4덩어리 설계도

```mermaid
flowchart TB
  Args[DeclareLaunchArgument x17]
  FS[fusion_spatial IncludeLaunch]
  SO[stamp_offset_image_node]
  FSM[fusion_sync_monitor IncludeLaunch]
  WD[ExecuteProcess app.py]

  Args --> FS
  Args --> SO
  Args --> FSM
  Args --> WD

  FS -->|"launch_camera/lidar/gps/tf/spatial"| NodesCamLidGps[multi_camera + rslidar + gps + tf + spatial_fusion]
  SO -->|"If launch_stamp_offset"| TopicAdj["/camera0/image_raw_stamp_adj"]
  FSM -->|"If launch_monitor"| TopicSync["/fusion/sync_status"]
  WD -->|"If launch_web"| Port8080["HTTP :8080 /fusion"]
```

`LaunchDescription` **등록 순서** (실제 기동 순서와 유사):

```172:195:ros2-4cam/launch/fusion_nuvo_demo.launch.py
    return LaunchDescription([
        launch_rviz_arg,
        ...
        fusion_spatial,
        stamp_offset_node,
        fusion_sync_monitor,
        web_dashboard,
    ])
```

| # | Action | 조건 | 산출 |
|---|--------|------|------|
| 1 | `fusion_spatial` | 항상 | cam/lidar/gps/tf/spatial |
| 2 | `stamp_offset_image_node` | `launch_stamp_offset:=true` | stamp_adj 토픽 |
| 3 | `fusion_sync_monitor` | `launch_monitor:=true` | `/fusion/sync_status` |
| 4 | `ExecuteProcess app.py` | `launch_web:=true` | Web UI |

---

## 주요 launch 인자 (소스 기본값)

| 인자 | 기본값 | monitor/Web에 전달 |
|------|--------|-------------------|
| `stamp_offset_sec` | `0.034465` | monitor `camera_stamp_offset_sec`, stamp node |
| `baseline_delta_ms` | `3.117` | monitor |
| `check_gps` | `false` | monitor (실내) |
| `monitor_camera_topic` | `/camera0/image_raw` | monitor |
| `live_projection` | `false` | env `LIVE_PROJECTION` |
| `lidar_preview` | `true` | env `LIDAR_PREVIEW`, CLI `--lidar-preview` |
| `projection_mp4` | `docs/reports/projection/demo.mp4` | CLI `--projection-mp4` |

---

## fusion_spatial — 센서 스택

[02-boot-and-launch.md](02-boot-and-launch.md) 트리의 **하위 구현**입니다.

```58:68:ros2-4cam/launch/fusion_spatial.launch.py
    multi_camera_node = Node(
        package="ros2_camera",
        executable="multi_camera_publisher",
        name="multi_camera_publisher",
        parameters=[
            LaunchConfiguration("params_file"),
            {"cameras.0.calibration_file": calib_default},
        ],
        ...
    )
```

NUVO demo는 `fusion_nuvo_demo`가 `params_file`을 **1ch** `cameras.yaml`로 넘깁니다 (L58–64).

| Node / Include | executable | 토픽(대표) |
|----------------|------------|------------|
| `multi_camera_publisher` | C++ | `/camera0/image_raw` |
| `rslidar_sdk_node` | C++ | `/rslidar_points` |
| `gps_bridge` / serial | — | `/gps/fix` |
| `static_tf` | — | TF tree |
| `spatial_fusion` | C++ | ENU/map (Web에서 직접 안 씀) |

---

## Web app 경로 해석 — `_resolve_web_app`

launch가 **어느 app.py**를 실행하는지 결정하는 핵심 함수:

```22:35:ros2-4cam/launch/fusion_nuvo_demo.launch.py
def _resolve_web_app(ros2_camera_share: str) -> str:
    """Installed: share/ros2_camera/app.py; dev fallback: ros2-4cam/web_dashboard/app.py."""
    candidates = [
        os.path.join(ros2_camera_share, "app.py"),
        os.path.join(ros2_camera_share, "web_dashboard", "app.py"),
    ]
    ...
    candidates.append(os.path.join(src_root, "ros2-4cam", "web_dashboard", "app.py"))
    for path in candidates:
        if os.path.isfile(path):
            return path
```

**설계 의도:** install share 우선 → 없으면 repo `ros2-4cam/web_dashboard/app.py` fallback.

---

## ExecuteProcess — app.py CLI + §4 env

```142:170:ros2-4cam/launch/fusion_nuvo_demo.launch.py
    web_dashboard = ExecuteProcess(
        cmd=[
            "python3", web_app,
            "--fusion-mode",
            "--lidar-preview",
            "--port", LaunchConfiguration("web_port"),
            ...
        ],
        additional_env={
            ...
            "MJPEG_QUALITY": os.environ.get("MJPEG_QUALITY", "60"),
            "LIDAR_BEV_MAX_POINTS": os.environ.get("LIDAR_BEV_MAX_POINTS", "25000"),
            "BEV_POLL_MS": os.environ.get("BEV_POLL_MS", "200"),
            ...
        },
        condition=IfCondition(LaunchConfiguration("launch_web")),
    )
```

| 태그 | 튜닝 방법 |
|------|-----------|
| `[env]` | launch `additional_env` 또는 셸 export 후 launch |
| `[python]` | `app.py` 수정 — install sync 주의 |
| `[cpp+colcon]` | monitor/stamp — launch 인자 + colcon |

---

## stamp_offset vs monitor

```mermaid
sequenceDiagram
  participant Cam as /camera0/image_raw
  participant Stamp as stamp_offset_image_node
  participant Mon as fusion_sync_monitor

  Cam->>Stamp: subscribe
  Stamp->>Stamp: republish +34.465ms stamp
  Note over Stamp: /camera0/image_raw_stamp_adj
  Cam->>Mon: monitor_camera_topic (기본 raw)
  Note over Mon: camera_stamp_offset_sec 파라미터로 동일 +34ms 적용
```

- **stamp node:** 별도 토픽으로 stamp 보정 이미지 발행 (소비자가 adj 토픽 구독 시)
- **monitor:** `camera_stamp_offset_sec`로 **구독 중인 cam 토픽** stamp에 동일 offset 적용 (`adjustedCameraStamp`)

Web MJPEG는 기본 `/camera0/image_raw` (launch `camera0_image_topic`).

---

## launch만으로 끄기/켜기

```bash
# Web OFF (CPU baseline)
ros2 launch ros2_camera fusion_nuvo_demo.launch.py launch_web:=false

# monitor OFF
ros2 launch ros2_camera fusion_nuvo_demo.launch.py launch_monitor:=false

# live cam+LiDAR overlay ON (CPU↑)
ros2 launch ros2_camera fusion_nuvo_demo.launch.py live_projection:=true
```

---

## 다음

[10-camera-sync-monitor.md](10-camera-sync-monitor.md) — `CameraManager` 캡처 루프 · `publishStatus()` 내부

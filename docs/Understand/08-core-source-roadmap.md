# 08 — Core Source Roadmap (Track 2 진입)

**읽는 시간:** 20분 · **선행:** Track 1 [01–07](README.md) · **목표:** 개념 문서에서 **어느 소스 파일을 열지** 1분 안에 결정

Track 1은 “무엇이 돌아가는가”, Track 2는 “**어느 함수·몇 줄**에서 그 일이 일어나는가”입니다.

---

## Track 1 → 첫으로 열 파일

| Track 1 문서 | 한 줄 목표 | **첫 소스** | **첫 함수/진입점** |
|--------------|-----------|-------------|-------------------|
| [01-big-picture](01-big-picture.md) | 시스템 1장 | [fusion_nuvo_demo.launch.py](../../ros2-4cam/launch/fusion_nuvo_demo.launch.py) | `generate_launch_description()` |
| [02-boot-and-launch](02-boot-and-launch.md) | Step 0/1 | [start_fusion_demo.sh](../../dev/fusion-ui/scripts/start_fusion_demo.sh) | L80 `exec ros2 launch` |
| [03-sensor-to-monitor](03-sensor-to-monitor.md) | sync_status | [fusion_sync_monitor_node.cpp](../../ros2-4cam/src/fusion_sync_monitor_node.cpp) | `publishStatus()` |
| [04-web-fusion-ui](04-web-fusion-ui.md) | Flask `/fusion` | [app.py](../../ros2-4cam/web_dashboard/app.py) | `WebDashboardNode`, `main()` |
| [05-bag-and-projection](05-bag-and-projection.md) | bag → MP4 | [project_lidar_to_image.py](../../dev/tsync-lab/scripts/project_lidar_to_image.py) | `main()` |
| [06-performance-wbs4](06-performance-wbs4.md) | drop·gate | [run_wbs_s4_profile_10min.sh](../../dev/fusion-ui/scripts/run_wbs_s4_profile_10min.sh) | embedded Python |
| [07-code-map](07-code-map.md) | 역색인 | 위 표 + [07-code-map.md](07-code-map.md) 표 | 증상 → 파일 |

---

## Track 2 읽기 순서 (2.5–3시간)

```mermaid
flowchart LR
  O08["08 로드맵"]
  O09["09 launch"]
  O10["10 camera+monitor"]
  O11["11 Web app"]
  O12["12 projection+gate"]
  O08 --> O09 --> O10 --> O11 --> O12
```

| 순서 | 문서 | 핵심 질문 |
|------|------|-----------|
| 1 | [09-launch-orchestration](09-launch-orchestration.md) | launch가 **몇 개 프로세스**를 어떻게 묶는가? |
| 2 | [10-camera-sync-monitor](10-camera-sync-monitor.md) | `/camera0/image_raw`는 **누가·어떻게** 만들고, drop은 **어디서** 판정하는가? |
| 3 | [11-web-app-pipeline](11-web-app-pipeline.md) | BEV JPEG·MJPEG·sync API는 **어느 스레드**에서? |
| 4 | [12-projection-gates-scripts](12-projection-gates-scripts.md) | offline MP4 vs live overlay **코드 분기**는? |

---

## 프로세스·노드 구성도

Step 1 기동 후 런타임에 떠 있는 **큰 줄기**만 표시합니다. (RViz·DeepStream 등은 생략)

```mermaid
flowchart TB
  subgraph shell [Shell]
    StartScript[start_fusion_demo.sh]
  end
  subgraph launch [fusion_nuvo_demo.launch.py]
    Spatial[fusion_spatial]
    Stamp[stamp_offset_image_node]
    Monitor[fusion_sync_monitor_node]
    WebProc[python3 app.py]
  end
  subgraph spatial [fusion_spatial.launch.py]
    CamPub[multi_camera_publisher]
    Lidar[rslidar_sdk_node]
    Gps[gps_bridge]
    Tf[static_tf]
    SpatialFusion[spatial_fusion]
  end
  StartScript --> launch
  Spatial --> CamPub
  Spatial --> Lidar
  Spatial --> Gps
  Spatial --> Tf
  Spatial --> SpatialFusion
  CamPub --> TopicCam["/camera0/image_raw"]
  Lidar --> TopicLid["/rslidar_points"]
  TopicCam --> Monitor
  TopicLid --> Monitor
  TopicCam --> Stamp
  Stamp --> TopicAdj["/camera0/image_raw_stamp_adj"]
  Monitor --> TopicSync["/fusion/sync_status"]
  TopicCam --> WebProc
  TopicLid --> WebProc
  TopicSync --> WebProc
```

---

## 데이터 흐름 (토픽 중심)

```mermaid
flowchart LR
  Dev["/dev/video0"]
  CamPub[multi_camera_publisher]
  Lidar[rslidar_sdk]
  Mon[fusion_sync_monitor]
  Web[app.py]
  Browser[Browser /fusion]

  Dev --> CamPub
  CamPub -->|"Image 10Hz"| Mon
  CamPub -->|"Image 10Hz"| Web
  Lidar -->|"PointCloud2 10Hz"| Mon
  Lidar -->|"PointCloud2 10Hz"| Web
  Mon -->|"SyncStatus 1Hz"| Web
  Web -->|"MJPEG / JSON"| Browser
```

---

## 핵심 파일 5축 + 수정 태그

| 축 | 파일 | 태그 | Track 2 문서 |
|----|------|------|--------------|
| **기동** | [start_fusion_demo.sh](../../dev/fusion-ui/scripts/start_fusion_demo.sh), [fusion_nuvo_demo.launch.py](../../ros2-4cam/launch/fusion_nuvo_demo.launch.py) | shell / python | [09](09-launch-orchestration.md) |
| **카메라** | [multi_camera_publisher.cpp](../../ros2-4cam/src/multi_camera_publisher.cpp), [camera_manager.cpp](../../ros2-4cam/src/camera_manager.cpp) | cpp+colcon | [10](10-camera-sync-monitor.md) |
| **동기화** | [fusion_sync_monitor_node.cpp](../../ros2-4cam/src/fusion_sync_monitor_node.cpp), [SyncStatus.msg](../../ros2-4cam/msg/SyncStatus.msg) | cpp+colcon | [10](10-camera-sync-monitor.md) |
| **Web** | [app.py](../../ros2-4cam/web_dashboard/app.py), [lidar_viz.py](../../ros2-4cam/web_dashboard/lidar_viz.py), [projection_core.py](../../ros2-4cam/web_dashboard/projection_core.py) | python | [11](11-web-app-pipeline.md) |
| **offline·gate** | [project_lidar_to_image.py](../../dev/tsync-lab/scripts/project_lidar_to_image.py), profile/gate scripts | python / shell | [12](12-projection-gates-scripts.md) |

**범위 밖 (07-code-map으로 위임):** RoboSense 드라이버 내부, `spatial_fusion` ENU 변환, DeepStream inference.

---

## install vs dev 경로 (자주 헷갈림)

| 구분 | 경로 | 확인 |
|------|------|------|
| **소스 (편집)** | `ros2-4cam/web_dashboard/app.py` | git diff |
| **install (launch가 찾을 수 있음)** | `ros2-4cam/ros2_ws/install/ros2_camera/share/ros2_camera/...` | `_resolve_web_app()` 후보 순회 |
| **launch** | install share의 `fusion_nuvo_demo.launch.py` | `colcon build` 후 재기동 |

Web만 수정했는데 반영이 안 되면 install 복사 또는 dev fallback 경로를 확인하세요. → [09-launch-orchestration.md](09-launch-orchestration.md) § `_resolve_web_app`.

---

## Track 2 체크리스트 (미리보기)

Track 2를 끝내면 [README.md](README.md) Track 2 체크리스트 4문항에 답할 수 있어야 합니다.

- `publishStatus()`가 계산하는 필드
- BEV JPEG worker 이름
- launch에서 `app.py` 경로 결정
- bag MP4 vs live projection 분기

---

## 다음

[09-launch-orchestration.md](09-launch-orchestration.md) — shell → `ros2 launch` → 4덩어리 시퀀스

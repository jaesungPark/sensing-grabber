# 07 — Code Map (기능 → 파일 역색인)

**읽는 시간:** 15분 · **선행:** Block 1–4 전체 · **목표:** 수정 요청 시 **어느 파일을 열지** 30초 안에 찾을 수 있다

---

## 진입·기동

| 바꾸고 싶은 것 | 파일 | 태그 |
|----------------|------|------|
| demo 한 줄 기동 | [`dev/fusion-ui/scripts/start_fusion_demo.sh`](../../dev/fusion-ui/scripts/start_fusion_demo.sh) | shell |
| HW bootstrap | [`dev/fusion-ui/scripts/nuvo_hw_bootstrap.sh`](../../dev/fusion-ui/scripts/nuvo_hw_bootstrap.sh) | sudo |
| launch 조합 | [`ros2-4cam/launch/fusion_nuvo_demo.launch.py`](../../ros2-4cam/launch/fusion_nuvo_demo.launch.py) | python |
| cam+lidar+gps stack | [`ros2-4cam/launch/fusion_spatial.launch.py`](../../ros2-4cam/launch/fusion_spatial.launch.py) | python |
| WS source | [`dev/tsync-lab/scripts/source_fusion_ws.bash`](../../dev/tsync-lab/scripts/source_fusion_ws.bash) | shell |

---

## 센서·동기화

| 바꾸고 싶은 것 | 파일 | 태그 |
|----------------|------|------|
| 카메라 해상도·FPS | [`ros2-4cam/config/cameras.yaml`](../../ros2-4cam/config/cameras.yaml) | yaml |
| cam publisher | [`ros2-4cam/src/multi_camera_publisher.cpp`](../../ros2-4cam/src/multi_camera_publisher.cpp) | cpp |
| LiDAR driver | [`robosense_ws/src/rslidar_sdk/`](../../robosense_ws/src/rslidar_sdk/) | cpp |
| stamp +34ms | [`robosense_ws/src/timestamp_recorder/`](../../robosense_ws/src/timestamp_recorder/) | cpp |
| **drop·Hz·sync** | [`ros2-4cam/src/fusion_sync_monitor_node.cpp`](../../ros2-4cam/src/fusion_sync_monitor_node.cpp) | cpp+colcon |
| SyncStatus 정의 | [`ros2-4cam/msg/SyncStatus.msg`](../../ros2-4cam/msg/SyncStatus.msg) | msg |
| extrinsic | [`ros2-4cam/config/extrinsics.yaml`](../../ros2-4cam/config/extrinsics.yaml) | yaml |
| GPS ENU | [`robosense_ws/src/spatial_fusion/`](../../robosense_ws/src/spatial_fusion/) | cpp |

---

## Web·시각화

| 바꾸고 싶은 것 | 파일 | 태그 |
|----------------|------|------|
| Flask·구독·env | [`ros2-4cam/web_dashboard/app.py`](../../ros2-4cam/web_dashboard/app.py) | python |
| `/fusion` HTML | [`ros2-4cam/web_dashboard/templates/fusion_sync.html`](../../ros2-4cam/web_dashboard/templates/fusion_sync.html) | html |
| BEV render | [`ros2-4cam/web_dashboard/lidar_viz.py`](../../ros2-4cam/web_dashboard/lidar_viz.py) | python |
| FOV·subsample | [`ros2-4cam/web_dashboard/lidar_fov.py`](../../ros2-4cam/web_dashboard/lidar_fov.py) | python |
| live/offline 투영 | [`ros2-4cam/web_dashboard/projection_core.py`](../../ros2-4cam/web_dashboard/projection_core.py) | python |
| §4 launch env | [`fusion_nuvo_demo.launch.py`](../../ros2-4cam/launch/fusion_nuvo_demo.launch.py) L160–166 | env |

---

## bag·투영·gate

| 바꾸고 싶은 것 | 파일 | 태그 |
|----------------|------|------|
| bag 녹화 | [`dev/tsync-lab/scripts/record_fusion_bag.sh`](../../dev/tsync-lab/scripts/record_fusion_bag.sh) | shell |
| bag → MP4 | [`dev/tsync-lab/scripts/project_lidar_to_image.py`](../../dev/tsync-lab/scripts/project_lidar_to_image.py) | python |
| projection gate | [`dev/fusion-ui/scripts/run_wbs_s2_projection_gate.sh`](../../dev/fusion-ui/scripts/run_wbs_s2_projection_gate.sh) | shell |
| bag gate | [`dev/fusion-ui/scripts/check_fusion_bag_gate.py`](../../dev/fusion-ui/scripts/check_fusion_bag_gate.py) | python |
| §4 profile | [`dev/fusion-ui/scripts/run_wbs_s4_profile_10min.sh`](../../dev/fusion-ui/scripts/run_wbs_s4_profile_10min.sh) | shell |
| §4 week gate | [`dev/fusion-ui/scripts/run_wbs_s4_week3_gate.sh`](../../dev/fusion-ui/scripts/run_wbs_s4_week3_gate.sh) | shell |
| gate 일괄 | [`dev/fusion-ui/scripts/run_wbs_gates.sh`](../../dev/fusion-ui/scripts/run_wbs_gates.sh) | shell |

---

## 리포트·문서

| 산출 | 경로 |
|------|------|
| 프로파일 | [`docs/reports/s4_profile_after.json`](../reports/s4_profile_after.json) |
| §4 gate | [`docs/reports/s4_week3_gate.json`](../reports/s4_week3_gate.json) |
| projection gate | [`docs/reports/s2_projection_gate.json`](../reports/s2_projection_gate.json) |
| MP4 | [`docs/reports/projection/demo.mp4`](../reports/projection/demo.mp4) |
| 운영 정본 | [`docs/fusion-nuvo-demo-runbook.md`](../fusion-nuvo-demo-runbook.md) |
| 학습 가이드 | [`docs/Understand/README.md`](README.md) |

---

## 증상 → 파일 (트러블슈팅捷徑)

| 증상 | 먼저 볼 파일 |
|------|-------------|
| cam 발행 0 | Step 0, v4l2, `cameras.yaml`, `release_camera_devices.sh` |
| drop_ratio 높음 | `fusion_sync_monitor_node.cpp`, `app.py` CPU, runbook 측정 preset |
| Web 8080 refused | `launch_web:=false` 여부, `app.py` crash log |
| MP4 탭 empty | `s2_projection_gate`, `projection_mp4` launch arg |
| install app 불일치 | `ros2_ws/install/.../app.py` vs `ros2-4cam/web_dashboard/app.py` sync |

---

## colcon / install 메모

| 패키지 | 빌드 |
|--------|------|
| `ros2_camera` (monitor, msg) | `colcon build` in `ros2-4cam/ros2_ws` |
| `app.py` only | install share에 **수동 cp** 또는 rebuild |
| `rslidar_sdk`, `spatial_fusion` | `robosense_ws` colcon |

---

## 2시간 세션 마무리

[README.md](README.md) 체크리스트 4줄을 채웠는지 확인.

**정본으로 넘어갈 때:** runbook Step 0/1, verify gate 절차.

---

## 다음에 읽을 소스 (3개)

1. [`docs/fusion-launch-topic-spec.md`](../fusion-launch-topic-spec.md) — 토픽·TF 정본
2. [`docs/fusion-vendor-pack/verify.md`](../fusion-vendor-pack/verify.md) — gate 기준
3. [`docs/fusion-wbs-7weeks.md`](../fusion-wbs-7weeks.md) — 주차별 WBS

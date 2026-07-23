# 12 — Projection & Gate Scripts

**읽는 시간:** 30분 · **선행:** [11-web-app-pipeline.md](11-web-app-pipeline.md), [05-bag-and-projection.md](05-bag-and-projection.md), [06-performance-wbs4.md](06-performance-wbs4.md) · **목표:** **offline bag MP4** 파이프라인과 **§4 profile/gate** 스크립트를 코드 흐름으로 추적

---

## live vs offline — 설계 비교

```mermaid
flowchart TB
  subgraph live [Live Web — app.py]
    LSub["/rslidar_points sub"]
    LEng[projection_core.ProjectionEngine]
    LOut["/api/projection_frame.jpg"]
  end
  subgraph offline [Offline bag — project_lidar_to_image.py]
    Bag[rosbag2 read]
    Pairs[_nearest_pairs]
    Proj[_project + _draw_overlay]
    MP4[demo.mp4]
  end
  subgraph embed [Web embed]
    Path["--projection-mp4"]
    API["/api/projection"]
  end

  LSub --> LEng --> LOut
  Bag --> Pairs --> Proj --> MP4
  MP4 --> Path --> API
```

| 항목 | Live (`projection_core.py`) | Offline (`project_lidar_to_image.py`) |
|------|----------------------------|----------------------------------------|
| 입력 | ROS PointCloud2 + cam frame | bag Image + PointCloud2 |
| 시간 정렬 | 최신 pts + 현재 cam | stamp nearest pair, `max_dt_ms` |
| downsampling | `subsample_points` + FOV | `_fov_crop` + `--voxel-size` |
| 출력 | JPEG buffer | PNG + MP4 + `projection_meta.json` |
| NUVO demo | **OFF** (`live_projection:=false`) | gate로 생성한 `demo.mp4` embed |

공통 수학: extrinsic `T_lidar_opt`, calib `K,D`, `cv2.projectPoints`, optical frame 변환.

---

## project_lidar_to_image.py — offline 파이프라인

```mermaid
flowchart LR
  Read["_read_bag"]
  Pair["_nearest_pairs"]
  XYZ["_cloud_xyz"]
  FOV["_fov_crop"]
  Vox["_voxel_downsample"]
  Proj["_project"]
  Draw["_draw_overlay"]
  MP4["_write_mp4"]

  Read --> Pair
  Pair --> XYZ --> FOV --> Vox --> Proj --> Draw --> MP4
```

### main() 분기

```391:443:dev/tsync-lab/scripts/project_lidar_to_image.py
    if args.self_test or not args.bag:
        return run_self_test(...)

    T_lidar_opt, _ = _load_extrinsics(extrinsics, delta_rpy)
    K, D, calib_w, calib_h = _load_calib(calib)
    images, clouds = _read_bag(...)
    pairs, skipped_dt = _nearest_pairs(images, clouds, args.max_dt_ms)
    ...
    for idx, (img, cloud_msg, _dt_ms) in enumerate(use_pairs):
        pts = _cloud_xyz(cloud_msg)
        pts = _fov_crop(pts)
        pts = _voxel_downsample(pts, args.voxel_size)
        uv, depth = _project(T_lidar_opt, K_img, D_img, pts)
        overlay = _draw_overlay(img, uv, depth)
        mp4_frames.append(overlay)
```

| CLI | 기본 | 역할 |
|-----|------|------|
| `--bag` | (required for real) | rosbag2 경로 |
| `--max-dt-ms` | 100 | pair 스킵 임계 |
| `--voxel-size` | 0 | 3D voxel downsample [m] |
| `--fps` / `--duration-sec` | 10 / 15 | MP4 길이 |
| `--self-test` | — | bag 없이 synthetic |

### _nearest_pairs

```260:278:dev/tsync-lab/scripts/project_lidar_to_image.py
def _nearest_pairs(...):
    for ts, img in images:
        j = min(range(len(cloud_ts)), key=lambda k: abs(cloud_ts[k] - ts))
        dt_ms = abs(cloud_ts[j] - ts) / 1e6
        if dt_ms <= max_dt_ms:
            pairs.append((img, clouds[j][1], dt_ms))
        else:
            skipped += 1
```

`skip_ratio` = skipped / len(images) → gate·meta에 기록.

### extrinsic 로드

`_load_extrinsics` (L52–73): `extrinsics.yaml` → `T_bl_lidar`, `T_bl_cam` → `T_lidar_cam` → optical frame.

[projection_core.py](../../ros2-4cam/web_dashboard/projection_core.py) `load_extrinsics`와 **동일 공식** (live Web용).

---

## projection_core.py — live용

| 함수 | 역할 |
|------|------|
| `cloud_xyz_from_pointcloud2` | ROS msg → N×3 (BEV·overlay 공용) |
| `load_extrinsics` / `load_calib` | yaml |
| `project_points` | lidar → image uv + depth |
| `ProjectionEngine.render` | cam frame + pts → overlay BGR |

Web BEV는 `ProjectionEngine` 없이 `lidar_viz.render_bev`만 사용.

---

## Gate 스크립트 관계

```mermaid
flowchart TB
  Gates[run_wbs_gates.sh]
  S2Proj[run_wbs_s2_projection_gate.sh]
  BagGate[check_fusion_bag_gate.py]
  S4Prof[run_wbs_s4_profile_10min.sh]
  S4Week[run_wbs_s4_week3_gate.sh]

  Gates --> S2Proj
  Gates --> BagGate
  Gates --> S4Week
  S4Week --> S4Prof
  S4Week --> S2Proj
  S4Week --> BagGate
```

| 스크립트 | 산출 | PASS 기준(요약) |
|----------|------|-----------------|
| `run_wbs_s2_projection_gate.sh` | `s2_projection_gate.json`, `demo.mp4` | skip_ratio, duration |
| `check_fusion_bag_gate.py` | bag gate JSON | topic·duration |
| `run_wbs_s4_profile_10min.sh` | `s4_profile_*.json` | drop_ratio, Hz band |
| `run_wbs_s4_week3_gate.sh` | `s4_week3_gate.json` | 위 항목 통합 |

---

## run_wbs_s4_profile_10min.sh — profile 시퀀스

```mermaid
sequenceDiagram
  participant User
  participant Script as run_wbs_s4_profile_10min.sh
  participant CPU as ps background log
  participant Py as embedded Python
  participant ROS as /fusion/sync_status
  participant JSON as OUT_JSON

  User->>Script: PROFILE_SEC=120 ...
  Script->>CPU: start ps sampler
  Script->>Py: python3 stdin heredoc
  Py->>Py: pick_source auto/http/rclpy
  loop n samples
    Py->>ROS: fetch sync_status
    Py->>Py: count lidar_drop camera_drop
  end
  Py->>JSON: drop_ratio hz stats PASS
  Script->>CPU: cleanup trap
```

### 샘플 소스 (rclpy)

Web OFF 또는 curl 실패 시 **rclpy 직접 구독** (~1 Hz/tick):

```108:142:dev/fusion-ui/scripts/run_wbs_s4_profile_10min.sh
def init_rclpy():
    ...
    class _Sampler(Node):
        def __init__(self):
            self.create_subscription(
                SyncStatus, "/fusion/sync_status", self._cb, 10)
```

| env | 기본 | 의미 |
|-----|------|------|
| `PROFILE_SEC` | 60 | 측정 길이 |
| `SAMPLE_INTERVAL_SEC` | 1 | 샘플 간격 |
| `SAMPLE_SOURCE` | auto | http 실패 → rclpy |
| `MAX_DROP_RATIO` | 0.01 | strict PASS |

산출 예: [docs/reports/s4_profile_after.json](../reports/s4_profile_after.json)

---

## run_wbs_s4_week3_gate.sh — 통합 gate

```31:41:dev/fusion-ui/scripts/run_wbs_s4_week3_gate.sh
if [[ "${SKIP_PROFILE}" != "1" ]]; then
  if [[ -f "${PROFILE_AFTER}" ]]; then
    pass_profile=1
  else
    if OUT_JSON="${PROFILE_AFTER}" PROFILE_SEC="${PROFILE_SEC}" \
      bash "${SCRIPTS}/run_wbs_s4_profile_10min.sh"; then
      pass_profile=1
```

| env | 용도 |
|-----|------|
| `SKIP_PROFILE=1` | 이미 만든 profile JSON 재사용 |
| `PROFILE_SEC=120` | gate용 (최종 600 권장) |
| `OUT_JSON` | `s4_week3_gate.json` |

---

## Web에서 MP4 노출

launch `projection_mp4` → app `--projection-mp4`:

```584:595:ros2-4cam/web_dashboard/app.py
    projection_mp4_path = (
        args.projection_mp4 or os.environ.get('PROJECTION_MP4', '') ...
    )
```

```498:528:ros2-4cam/web_dashboard/app.py
@app.route('/api/projection')
def get_projection():
    ...
    payload = {'available': True, 'url': f'/projection/demo.mp4?v={int(mtime)}', ...}
    # s2_projection_gate.json 메타 병합
```

`/fusion` 탭: offline MP4 재생 (live overlay와 별개).

---

## 수정·운영 포인트

| 목표 | 파일 | 태그 |
|------|------|------|
| MP4 품질/속도 | `project_lidar_to_image.py` `--voxel-size`, overlay max_points | python |
| gate 재실행 | `run_wbs_s2_projection_gate.sh` | shell |
| drop baseline | demo 기동 + `run_wbs_s4_profile_10min.sh` | shell |
| Web MP4 경로 | launch `projection_mp4:=...` | env |

---

## Track 2 마무리

[README.md](README.md) Track 2 체크리스트로 돌아가 4문항을 채워 보세요.

**정본:** [fusion-nuvo-demo-runbook.md](../fusion-nuvo-demo-runbook.md) · [fusion-vendor-pack/verify.md](../fusion-vendor-pack/verify.md)

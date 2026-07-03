# NUVO 센서 퓨전 데모 — 정본 Runbook

**2단계 실행:** Step 0 (하드웨어) → Step 1 (ROS + Web 한 번).  
A/B/F/D/M/C 분산 가이드는 **부록(고장 시)** 만 참고.

관련: [fusion-vendor-pack](fusion-vendor-pack/README.md) · [STAMP_OFFSET_CALIB](../dev/tsync-lab/STAMP_OFFSET_CALIB.md) · [Week1 요약](reports/nuvo-fusion-week1-summary.md) · [Week1 상세](reports/nuvo-fusion-week1-session-detail.md)

---

## 비전문가용 한 장 요약

**비유:** 눈(카메라)·레이더(LiDAR)·GPS 세 센서가 **같은 시계**를 보고 **같은 지도** 위에 찍히게 맞춘 뒤, 화면 한 장에 “잘 맞는지(초록/빨강)” 보여 줍니다.

1. **Step 0 — 하드웨어 준비** (재부팅·카메라 재연결 후 1회, sudo)  
   CCG3 드라이버·PCIe 초기화·(선택) PTP 마스터
2. **Step 1 — 소프트웨어 한 번에** (일반 사용자, 터미널 1개)  
   카메라·LiDAR·GPS·지도·**시간 보정(+34 ms)**·**감시(1 Hz)**·**웹** 동시 기동
3. **확인** — 브라우저 `/fusion`: 영상 + Camera/LiDAR/Δt **초록**이면 OK

---

## 실행 흐름

```mermaid
flowchart TB
  subgraph step0 [Step0 한번 per boot]
    HW[load_modules + pcie_init]
    HW --> PTP[PTP master 선택]
  end
  subgraph step1 [Step1 한번 ros2 launch]
    CAM[multi_camera 1ch]
    LID[rslidar_sdk]
    GPS[gps_bridge gpsd]
    TF[static_tf + spatial_fusion]
    OFF[stamp_offset_image 0.034465]
    MON[fusion_sync_monitor]
    WEB[web_dashboard /fusion]
    CAM --> OFF
    OFF --> MON
    CAM --> WEB
    LID --> MON
    GPS --> MON
  end
  step0 --> step1
  step1 --> UI[브라우저 192.168.x.x:8080/fusion]
  step1 --> VERIFY[선택 smoke/verify]
```

| 단계 | 명령 | 터미널 |
|------|------|--------|
| **0** | `sudo dev/.../nuvo_hw_bootstrap.sh` | 1회 (재부팅·카메라 재연결 후) |
| **1** | `start_fusion_demo.sh` 또는 `ros2 launch ... fusion_nuvo_demo.launch.py` | **1개** |

C(verify/bag)는 상시 터미널이 아님 — `--verify` 또는 별도 1회 스크립트.

---

## Step 0 — 하드웨어 bootstrap

```bash
sudo ~/works/sensing-grabber/dev/fusion-ui/scripts/nuvo_hw_bootstrap.sh --ptp enp0s31f6 P2P
```

수동과 동일: `load_modules.sh` → `pcie_init_card0.sh` → `timesync_ptp_master.sh`

**선택 — 카메라만 확인 (Step 0 후, 1분 정도 후):**

```bash
v4l2-ctl --stream-mmap --stream-count=5 -d /dev/video0 --verbose
```

**주의**

- `multi_camera` / `fusion_nuvo_demo` **실행 중에는 `pcie_init` 금지** (`/dev/video*` busy)
- Step 0은 **sudo**만; v4l2·ROS는 **일반 사용자**
- v4l2·launch **타이밍은 수동** — PTP 후 프레임 나올 때까지 기다렸다가 Step 1

---

## Step 1 — ROS + Web (한 번)

```bash
export ROS_DOMAIN_ID=0
~/works/sensing-grabber/dev/fusion-ui/scripts/start_fusion_demo.sh
```

카메라 확인은 **수동** (Step 0 후, 필요할 때):

```bash
v4l2-ctl --stream-mmap --stream-count=5 -d /dev/video0 --verbose
```

또는 launch 직접:

```bash
export ROS_DOMAIN_ID=0
set +u && source ~/works/sensing-grabber/dev/tsync-lab/scripts/source_fusion_ws.bash
ros2 launch ros2_camera fusion_nuvo_demo.launch.py
```

### 브라우저

```
http://<NUVO-IP>:8080/fusion
```

### Pass 기준 (Web 패널)

| 표시 | 의미 |
|------|------|
| Camera / LiDAR Hz **초록** (≥8 Hz) | 센서 수신 OK |
| Δt (cam–lidar) **초록** | baseline 대비 허용 범위 (기본 +3.117 ms ±10 ms) |
| **overall / sync_ok 초록** | 퓨전 sync OK |

영상(MJPEG)은 **raw** `/camera0/image_raw`, Δt 판정은 monitor **raw stamp + offset, nearest 매칭** 기준.

### 자주 쓰는 launch 인자

```bash
ros2 launch ros2_camera fusion_nuvo_demo.launch.py \
  stamp_offset_sec:=0.034465 \
  baseline_delta_ms:=3.117 \
  check_gps:=false \
  gps_source:=gpsd \
  launch_web:=true \
  web_port:=8080
```

- `check_gps:=false` — 실내 GPS skip (NUVO 기본)
- `gps_source:=serial` — serial GPS 사용 시 ([100-nuvo-gps-serial-fusion-resolution.md](100-nuvo-gps-serial-fusion-resolution.md))

---

## 선택 — 자동 검증

데모가 **이미 떠 있는** 상태:

```bash
~/works/sensing-grabber/dev/fusion-ui/scripts/run_wbs_s3_week1_smoke.sh
```

기동 + 검증 한 번 (백그라운드 launch 후 smoke):

```bash
~/works/sensing-grabber/dev/fusion-ui/scripts/start_fusion_demo.sh --verify
```

토픽만 빠르게:

```bash
NUM_CAMERAS=1 CHECK_GPS=0 \
  ~/works/sensing-grabber/dev/fusion-ui/scripts/verify_fusion_topics.sh 8
```

---

## Step 1에 포함되는 구성

| 구성 | launch / 노드 | 기본값 |
|------|----------------|--------|
| Camera 1ch | `fusion_spatial` → `multi_camera` | `cameras.yaml` |
| LiDAR | `fusion_spatial` → `rslidar_sdk` | on |
| GPS | `gps_bridge` | `gps_source:=gpsd` |
| TF + spatial | `static_tf` + `spatial_fusion` | on |
| Stamp offset | `stamp_offset_image_node` | `0.034465` s → `_stamp_adj` (bag·다운스트림) |
| Sync monitor | `fusion_sync_monitor_node` | Hz=`/camera0/image_raw`, Δt=raw+offset **nearest**, baseline=3.117 ms |
| Web | `web_dashboard/app.py` | port 8080, `/fusion` (MJPEG=raw) |

---

## 부록 A — 터미널 분리 디버그 (고장 시만)

| 터미널 | 역할 | 명령 |
|--------|------|------|
| **A** | Camera | `ros2 launch ros2_camera multi_camera.launch.py params_file:=.../cameras.yaml` |
| **B** | LiDAR | `ros2 launch rslidar_sdk start.py` |
| **F** | GPS·TF·spatial | `ros2 launch ros2_camera fusion_spatial.launch.py launch_camera:=false launch_lidar:=false launch_rviz:=false gps_source:=gpsd` |
| **D** | Stamp offset (단독) | `ros2 run timestamp_recorder stamp_offset_image_node ...` — **demo launch에 포함됨; baseline bag offset과 이중 적용 금지** |
| **M** | Monitor + Web | `fusion_sync_monitor.launch.py` + `FUSION_MODE=1 python3 .../app.py` |
| **C** | 검증·bag | launch 없이 스크립트만 |

상세 launch 트리: [fusion-vendor-pack/launch-tree.md](fusion-vendor-pack/launch-tree.md)

---

## 부록 B — baseline bag / C 검증

시간 offset 캘리브: [STAMP_OFFSET_CALIB.md](../dev/tsync-lab/STAMP_OFFSET_CALIB.md)

Bag 녹화 (별도):

```bash
~/works/sensing-grabber/dev/fusion-ui/scripts/record_fusion_bag.sh
```

§2 projection gate (bag 필요):

```bash
~/works/sensing-grabber/dev/fusion-ui/scripts/run_wbs_s2_projection_gate.sh
```

---

## 부록 C — 트러블슈팅

| 증상 | 원인 | 조치 |
|------|------|------|
| Δt **~500 ms** NG | monitor 중복 또는 last–last (구버전) | `release --kill` → demo 1회; log에 `delta=nearest` 확인 |
| sync_ok NG, Hz OK | baseline/offset 불일치 | `stamp_offset_sec`, `baseline_delta_ms` 재확인; bag nearest p50 |
| Web Camera Hz << raw | `_stamp_adj` 병목 (표시만) | monitor는 raw 기준 (demo launch 기본) |
| `/fusion/sync_status` duplicate | demo 2회 기동 | `release --kill`; `start_fusion_demo` preflight |
| Web NumPy/cv_bridge 오류 | NumPy 2.x | `web_dashboard/requirements.txt` (`numpy<2`) |
| 카메라 **발행 0** | Step 0 직후 launch (트리거 미준비) | v4l2 OK 확인 후 Step 1 재실행 |
| `/dev/video0` **Device busy** | `v4l2-ctl`와 ROS **동시** 사용 | v4l2 **완전 종료** 후 Step 1; `release_camera_devices.sh --kill` |
| OpenCV/V4L2 open 실패 | 위 busy 직후 launch | 점유 해제 후 재시작 |
| Web `python3-14` exit 2 | install 경로 `app.py` 불일치 | `colcon build` 후 launch 재시작 (패치됨) |
| `/fusion/sync_status` 없음 | monitor 미기동 | `launch_monitor:=true` (demo 기본 on) |

---

## WBS §3 1주차 매핑

| NO | 2단계 후 |
|----|----------|
| NO1 sync monitor | `fusion_nuvo_demo.launch.py` 포함 |
| NO2 Web 패널 | 동 launch + `/fusion` |
| NO3 vendor-pack | **본 runbook이 정본** |

**Pass 기록 (2026-07-02):** [nuvo-fusion-week1-summary.md](reports/nuvo-fusion-week1-summary.md) · Gate JSON [s3_week1_gate.json](reports/s3_week1_gate.json)

```bash
# demo 1개 떠 있는 상태에서
~/works/sensing-grabber/dev/fusion-ui/scripts/run_wbs_s3_week1_smoke.sh
```

**재시작:** demo **1회만** — `release_camera_devices.sh --kill` 후 `start_fusion_demo.sh` (monitor 중복 금지).

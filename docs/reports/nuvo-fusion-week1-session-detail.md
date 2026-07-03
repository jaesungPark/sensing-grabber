# NUVO Fusion Week1 — 세션 상세 기록 (2026-06-29 ~ 2026-07-02)

**목표:** Step 0 (HW) + Step 1 (fusion demo) 통합, WBS §3 1주차 smoke Pass  
**최종:** 2026-07-02 smoke **PASS=YES**, Web `/fusion` **PASS**  
**요약:** [nuvo-fusion-week1-summary.md](nuvo-fusion-week1-summary.md)

---

## 1. 아키텍처 (정본)

```text
Step 0 (sudo, per boot)
  load_modules → pcie_init_card0 → ptpd enp0s31f6 P2P (CCG3/grabber)

LiDAR PTP (별도, enp8s0)
  chrony NMEA → ptp4l GM (PTP-P2P UDP) → Airy LiDAR

Step 1 (1 terminal)
  fusion_nuvo_demo.launch.py
    fusion_spatial (camera 1ch + rslidar + gpsd + TF + spatial)
    stamp_offset_image_node (+0.034465 s → _stamp_adj)
    fusion_sync_monitor (raw Hz + offset Δt, nearest 매칭)
    web_dashboard /fusion (8080)
```

정본 runbook: [docs/fusion-nuvo-demo-runbook.md](../fusion-nuvo-demo-runbook.md)

---

## 2. 구현·변경 이력

### 2.1 Step 0 — `nuvo_hw_bootstrap.sh`

- `load_modules.sh` + `pcie_init_card0.sh` + (선택) `--ptp IFACE P2P`
- PTP settle 90s, bootstrap 내 v4l2 자동 검사 **제거** (수동과 동일)
- v4l2·launch 타이밍은 **운영자 수동**

### 2.2 Step 1 — `start_fusion_demo.sh` + `fusion_nuvo_demo.launch.py`

- `source_fusion_ws.bash` + 단일 launch
- `/dev/video0` busy 시 **중단** (v4l2/이전 launch 충돌 방지)
- Web `app.py` install 경로: `_resolve_web_app()` (share/ros2_camera/app.py)
- `--verify`: 백그라운드 launch + smoke

### 2.3 `fusion_sync_monitor_node` (2026-07-02)

| 변경 | 내용 |
|------|------|
| Hz | `/camera0/image_raw` 도착률 (adj republish 병목 회피) |
| Δt stamp | raw + `camera_stamp_offset_sec` (= launch `stamp_offset_sec`) |
| Δt 매칭 | **nearest** lidar stamp (64프레임 버퍼, median 10샘플) — bag `nearest p50`과 동일 개념 |
| 로그 | `delta=nearest` |

**배경:** `_stamp_adj` republish가 CPU 병목(~4–8 Hz). raw 10 Hz와 Web Hz 불일치. last–last Δt ~500–600 ms는 10 Hz 위상 artifact였으나, 단일 monitor + nearest 후 **~7 ms**로 수렴.

### 2.4 `release_camera_devices.sh` (2026-07-02)

- **버그 수정:** video/port가 free일 때 `--kill`이 kill 블록 **실행 전 exit 0** → orphan monitor
- `--kill` 시 항상: monitor, stamp_offset, multi_camera, launch, web 종료
- `ros2 daemon stop/start` + graph에 monitor 잔존 WARN

### 2.5 `start_fusion_demo.sh` preflight

- `pgrep fusion_sync_monitor_node` 존재 시 **시작 거부** → 중복 demo 방지

---

## 3. 운영 중 확인된 이슈와 대응

| 이슈 | 원인 | 대응 |
|------|------|------|
| Web exit 2 | app.py install 경로 | `_resolve_web_app()` |
| Camera 0 publish | PTP/트리거 미준비, Step 0 생략 | Step 0 → v4l2 5프레임 → Step 1 |
| Device busy | v4l2 + launch 동시 | `release --kill` |
| Web 8080 busy | 이전 app.py | release에 web kill |
| Web Camera 5–7 Hz | monitor가 `_stamp_adj` 구독 | raw + offset |
| `_stamp_adj` 4–8 Hz | stamp_offset full image copy + Web MJPEG CPU | monitor는 raw; adj는 bag용 |
| Δt Web ~503–604 ms NG | last–last + **monitor 2개** | nearest + 단일 demo |
| `release --kill` 무효 | early exit 버그 | 스크립트 수정 |
| enp8s0 ptp4l FAULTY | HW `tx timestamp` timeout | **software** GM |
| `SyncStatus invalid` | workspace 미 source | `source_fusion_ws.bash` |
| RTPS SHM Error | CLI/daemon SHM lock | 보통 무해; `ros2 daemon stop` |
| chrony | `#* NMEA` (PPS formal 미충족) | 실내 운영 acceptable |

---

## 4. PTP / 시간축

| NIC | 프로세스 | 역할 |
|-----|----------|------|
| enp0s31f6 | `ptpd` P2P | CCG3/grabber (Step 0) |
| enp8s0 | `ptp4l` **software** GM | LiDAR PTP (수동 기동) |
| PC clock | chrony `#* NMEA` | Camera V4L2 stamp (REALTIME) |

HW conf (`time_stamping hardware`)는 `ethtool -T` capability 있으나 송신 TS polling 실패.  
임시 SW conf:

```bash
sed 's/time_stamping       hardware/time_stamping       software/' \
  dev/tsync-lab/conf/ptp4l-master-p2p-udp.TSYNC-2026-04.conf
```

**미완:** SW GM을 `run-ptp4l.sh` 또는 별도 conf로 정식화.

---

## 5. 검증 결과 타임라인

### 5.1 실패 패턴 (대표)

- `/camera0/image_raw` 토픽 없음 → demo 미기동 / camera crash
- Hz OK + `cam_lidar_delta_ms` ~603 ms + `sync_ok false`
- smoke: `verify_topics=YES`, `sync_status=NO`
- monitor **2개** + WARNING duplicate name

### 5.2 최종 Pass (2026-07-02 19:14 KST)

**`ros2 topic echo /fusion/sync_status --once`**

```yaml
camera_hz: ~9.52
lidar_hz: ~8.10
cam_lidar_delta_ms: 7.94
baseline_delta_ms: 3.117
delta_vs_baseline_ms: 4.82
camera_ok: true
lidar_ok: true
gps_ok: true
sync_ok: true
note: ''
```

**`run_wbs_s3_week1_smoke.sh`**

```text
PASS=YES
  verify_topics=YES
  sync_status=YES (sync_ok_count=3/3)
  web_api=YES
```

샘플 Δt: ~6.98–7.06 ms, `sync_ok: true` × 3.

**Web `/fusion`:** overall **PASS**, Camera ~8.3 Hz (drop 표시 가능), LiDAR 10 Hz, Δt ~5–8 ms.

Gate: [s3_week1_gate.json](s3_week1_gate.json)

---

## 6. Pass 기준 (Web + smoke)

| 항목 | 기준 |
|------|------|
| Camera / LiDAR Hz | ≥8 Hz (smoke verify ≥1 Hz) |
| cam−lidar Δt | nearest, baseline 3.117 ms ±10 ms |
| `sync_ok` | true |
| GPS | 실내 skip (`check_gps:=false`) |
| smoke | verify + sync_status + web_api 모두 YES |

---

## 7. 터미널 운영 (재발 방지)

| 터미널 | 역할 |
|--------|------|
| **A** | `ptp4l` enp8s0 — demo 동안 유지 |
| **B** | `start_fusion_demo.sh` — **1개만**, 로그·`delta=nearest` 확인 |
| **C** | `echo`, bag, smoke — demo **켠 채** |

**금지:** demo 떠 있는데 B에서 또 `start_fusion_demo` → monitor 2개.

**재시작 순서:**

1. B Ctrl+C  
2. `release_camera_devices.sh --kill` → `ros2 node list | grep fusion_sync` **0줄**  
3. B `start_fusion_demo.sh`  
4. C smoke  

---

## 8. 진단 명령 모음

```bash
# Hz
timeout 12 ros2 topic hz /camera0/image_raw
timeout 12 ros2 topic hz /rslidar_points

# monitor
source dev/tsync-lab/scripts/source_fusion_ws.bash
ros2 topic echo /fusion/sync_status --once

# bag nearest p50
ros2 bag record -o /tmp/stamp_check /camera0/image_raw /rslidar_points --max-bag-duration 10
python3 dev/tsync-lab/scripts/bag_header_stamp_sync.py --bag /tmp/stamp_check --mode nearest

# PTP
pgrep -af 'ptp4l|ptpd'
chronyc tracking
```

---

## 9. 빌드

```bash
cd ros2-4cam/ros2_ws
source /opt/ros/humble/setup.bash
colcon build --packages-select ros2_camera
```

monitor nearest 패치 반영 후 **demo 재시작 필수**.

---

## 10. 삭제·정리 후보 (별도 작업)

- Tier1: `*copy*`, `*.bak`, 미사용 `camera_publisher -isx031.cpp`  
- Tier0: colcon build/, `/tmp/stamp_check`, `disk_cleanup_nuvo.sh`  
- 상세 목록: 세션 중 제안한 Tier 0–4 표 참고

---

## 11. 다음 단계 (선택)

1. `run-ptp4l.sh` 또는 conf **software fallback** 정식화  
2. bag으로 `stamp_offset_sec` / `baseline_delta_ms` **재캘리브** (定常 점검)  
3. enp8s0 HW PTP 드라이버/`tx_timestamp_timeout` 조사  
4. formal NO1 (PPS `#*`) — 실외/ PPS 배선 시  
5. WBS §2 projection gate 등 bag 기반 gate (별도 runbook)

---

## 12. 관련 파일 인덱스

| 구분 | 경로 |
|------|------|
| Step 0 | `dev/fusion-ui/scripts/nuvo_hw_bootstrap.sh` |
| Step 1 | `dev/fusion-ui/scripts/start_fusion_demo.sh` |
| Release | `dev/fusion-ui/scripts/release_camera_devices.sh` |
| Smoke | `dev/fusion-ui/scripts/run_wbs_s3_week1_smoke.sh` |
| Launch | `ros2-4cam/launch/fusion_nuvo_demo.launch.py` |
| Monitor | `ros2-4cam/src/fusion_sync_monitor_node.cpp` |
| Offset 가이드 | `dev/tsync-lab/STAMP_OFFSET_CALIB.md` |
| PTP 가이드 | `docs/GPS-PPS-chrony-PTP-fusion-guide.md` |
| Gate JSON | `docs/reports/s3_week1_gate.json` |

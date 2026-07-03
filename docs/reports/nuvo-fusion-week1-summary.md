# NUVO Fusion Week1 — 진행 요약 (2026-07-02)

**상태:** WBS §3 1주차 smoke **PASS=YES** · Web `/fusion` **PASS**

관련 정본: [fusion-nuvo-demo-runbook.md](../fusion-nuvo-demo-runbook.md) · 상세: [nuvo-fusion-week1-session-detail.md](nuvo-fusion-week1-session-detail.md)

---

## 한 장 요약

| 단계 | 명령 | 결과 |
|------|------|------|
| **Step 0** | `sudo nuvo_hw_bootstrap.sh --ptp enp0s31f6 P2P` | CCG3 + grabber `ptpd` |
| **LiDAR PTP** | `ptp4l` enp8s0 **software** GM | HW TX TS → FAULTY, SW OK |
| **Step 1** | `start_fusion_demo.sh` (1회만) | camera + lidar + monitor + Web |
| **검증** | `run_wbs_s3_week1_smoke.sh` | **PASS=YES** |

---

## 최종 측정 (2026-07-02)

| 항목 | 값 | 판정 |
|------|-----|------|
| Camera Hz | ~9.5–10 Hz | OK |
| LiDAR Hz | ~8–10 Hz | OK |
| cam−lidar Δt (nearest) | **~7 ms** | OK |
| Δ vs baseline (3.117 ms) | **~4.8 ms** | OK (±10 ms) |
| `sync_ok` | **true** (3/3 samples) | OK |
| GPS | skip (실내) | OK |
| Gate JSON | `docs/reports/s3_week1_gate.json` | PASS |

---

## 해결한 핵심 이슈

1. **demo 중복 기동** — `fusion_sync_monitor_node` 2개 → Δt·sync 왜곡  
   → `release_camera_devices.sh --kill` 수정, `start_fusion_demo.sh` preflight
2. **Web Camera Hz 5–7 vs raw 10 Hz** — monitor가 `_stamp_adj` 구독  
   → raw + `stamp_offset_sec` 적용으로 Hz/Δt 분리
3. **Δt ~600 ms (last–last)** — monitor 비교 방식  
   → **nearest 매칭** + median (bag `nearest p50`과 동일 개념)
4. **enp8s0 ptp4l HW FAULTY** — `tx timestamp` timeout  
   → **software** `time_stamping` GM 운영
5. **`release --kill` 무동작** — video/port free 시 kill 블록 스kip  
   → `--kill` 시 항상 fusion 프로세스 종료

---

## 부팅 후 최소 절차

```bash
# A: LiDAR PTP (software, 별도 터미널 유지)
sudo killall ptp4l 2>/dev/null || true
TMP=$(mktemp)
sed 's/time_stamping       hardware/time_stamping       software/' \
  ~/works/sensing-grabber/dev/tsync-lab/conf/ptp4l-master-p2p-udp.TSYNC-2026-04.conf > "$TMP"
sudo ptp4l -f "$TMP" -i enp8s0 -m

# Step 0 (재부팅·카메라 재연결 후 1회)
sudo ~/works/sensing-grabber/dev/fusion-ui/scripts/nuvo_hw_bootstrap.sh --ptp enp0s31f6 P2P

# B: demo (0개 monitor 확인 후 1번만)
~/works/sensing-grabber/dev/fusion-ui/scripts/release_camera_devices.sh --kill
~/works/sensing-grabber/dev/fusion-ui/scripts/start_fusion_demo.sh

# C: smoke
~/works/sensing-grabber/dev/fusion-ui/scripts/run_wbs_s3_week1_smoke.sh
```

---

## 남은 선택 과제

- enp8s0 **HW PTP** 드라이버 이슈 (software GM으로 대체 중)
- `stamp_offset_sec` / baseline **bag 재캘리브** (정기 점검)
- Tier1 **copy/bak** 파일·colcon `build/` 디스크 정리
- `ptp4l` software conf를 runbook/스크립트에 **정식 반영** (수동 sed 제거)

---

## 산출물 경로

| 산출물 | 경로 |
|--------|------|
| Smoke gate | `docs/reports/s3_week1_gate.json` |
| Runbook | `docs/fusion-nuvo-demo-runbook.md` |
| Monitor (nearest Δt) | `ros2-4cam/src/fusion_sync_monitor_node.cpp` |
| Release / start | `dev/fusion-ui/scripts/release_camera_devices.sh`, `start_fusion_demo.sh` |

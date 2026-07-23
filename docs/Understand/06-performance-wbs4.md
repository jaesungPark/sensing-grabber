# 06 — Performance WBS §4

**읽는 시간:** 20분 · **선행:** [03](03-sensor-to-monitor.md), [04](04-web-fusion-ui.md), [05](05-bag-and-projection.md) · **목표:** §4 4개 NO와 산출물·실측 baseline을 설명할 수 있다

---

## WBS §4 네 NO

| NO | 항목 | 구현 | 산출 |
|----|------|------|------|
| **1** | 10분 프로파일 drop·Hz·CPU | [`run_wbs_s4_profile_10min.sh`](../../dev/fusion-ui/scripts/run_wbs_s4_profile_10min.sh) | `s4_profile_*.json` |
| **2** | LiDAR·투영 경감 | `lidar_fov.py`, `--voxel-size` | `s4_lidar_tune.txt` |
| **3** | Web 경량화 | launch env, BEV/MJPEG | `s4_web_tune.txt` |
| **4** | bag·MP4 회귀 | [`run_wbs_s4_week3_gate.sh`](../../dev/fusion-ui/scripts/run_wbs_s4_week3_gate.sh) | `s4_week3_gate.json` |

---

## NO1 — 프로파일 스크립트

```bash
cd ~/works/sensing-grabber
export ROS_DOMAIN_ID=0
set +u && source dev/tsync-lab/scripts/source_fusion_ws.bash; set -u

# spot check (기본 60s)
SAMPLE_SOURCE=ros OUT_JSON=docs/reports/s4_profile_after.json \
  dev/fusion-ui/scripts/run_wbs_s4_profile_10min.sh

# 최종 gate (600s)
PROFILE_SEC=600 ...
```

| env | 기본 | 설명 |
|-----|------|------|
| `PROFILE_SEC` | 60 | spot; gate 전 600 |
| `SAMPLE_SOURCE` | auto | Web ON→http, OFF→rclpy |
| `PROGRESS_EVERY` | 10 | 진행 로그 |

**Pass (strict):** `drop_ratio < 1%`, Hz p50 **8–12**

---

## 현장 baseline (2026-07, Web OFF, rclpy)

[`s4_profile_after.json`](../reports/s4_profile_after.json) 요약:

| 실행 | drop_ratio | cam p50 | lidar p50 | pass |
|------|------------|---------|-----------|------|
| 60s | ~14% | ~10 Hz | ~10 Hz | NO |
| 120s | ~12% | ~10 Hz | ~10 Hz | NO |
| 300s | **15.5%** | ~10 Hz | ~10 Hz | NO |

**해석:** Hz·sync 실사용 OK. drop strict FAIL → monitor 150ms gap + LiDAR 지터.  
WBS 허용: **한계+개선안** 문서화 ([verify.md §8](../fusion-vendor-pack/verify.md))

---

## NO2 — LiDAR 튜닝 (적용됨) `[env]` `[python]`

| 항목 | before → after |
|------|----------------|
| BEV max | 50k → **25k** |
| FOV | `lidar_fov.py` 공유 crop |
| offline voxel | `--voxel-size 0.2` (선택) |
| overlay | 12k → **8k** |

측정 preset: `LIDAR_BEV_MAX_POINTS=15000` (runbook B-4)

---

## NO3 — Web 튜닝 (적용됨) `[env]`

| 항목 | before → after |
|------|----------------|
| MJPEG quality | 65 → **60** |
| MJPEG sleep | 0.033 → **0.05** |
| BEV poll | 100 → **200 ms** |
| LiDAR QoS | RELIABLE → **BEST_EFFORT** |

**미구현 후보:** `BEV_RENDER_MIN_SEC` — 서버 BEV 5Hz cap (drop↓ 기대)

---

## NO4 — 통합 gate

```bash
BAG=/home/nx/bags/fusion_hand_20260703_151702 \
  SKIP_PROFILE=1 dev/fusion-ui/scripts/run_wbs_s4_week3_gate.sh
```

| 항목 | 상태 |
|------|------|
| projection | PASS (skip 3.16%) |
| bag | PASS |
| `s4_week3_gate.json` | PASS=YES |

---

## 시연 vs 측정 preset

runbook [B-4](../fusion-nuvo-demo-runbook.md):

- **시연용:** 25k pts, poll 200ms, q60, 탭 **열기**
- **측정용:** 15k pts, poll 300ms, q55, 탭 **닫기**

---

## 향후 (§8.5 / GPU)

| 후보 | 효과 | 난이도 |
|------|------|--------|
| BEV CuPy GPU | app.py CPU↓ | 중 |
| NVJPEG MJPEG | encode CPU↓ | 중 |
| monitor gap 2.0× | drop_ratio↓ | `[cpp+colcon]` |

4080/10208GC: **코드가 GPU를 쓸 때** 체감. 하드웨어만 교체로 drop 0% 보장 어려움.

---

## 정본 링크

- [verify.md §8](../fusion-vendor-pack/verify.md)
- [fusion-nuvo-demo-runbook.md B-4](../fusion-nuvo-demo-runbook.md)

---

## 다음에 읽을 소스 (3개)

1. [`dev/fusion-ui/scripts/run_wbs_s4_profile_10min.sh`](../../dev/fusion-ui/scripts/run_wbs_s4_profile_10min.sh)
2. [`docs/reports/s4_week3_gate.json`](../reports/s4_week3_gate.json)
3. [`ros2-4cam/launch/fusion_nuvo_demo.launch.py`](../../ros2-4cam/launch/fusion_nuvo_demo.launch.py) — §4 env

**다음 문서:** [07-code-map.md](07-code-map.md)

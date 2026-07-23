# 05 — Bag and Projection (offline MP4)

**읽는 시간:** 20분 · **선행:** [04-web-fusion-ui.md](04-web-fusion-ui.md) · **목표:** bag → MP4 → Web 탭 경로를 설명할 수 있다

---

## offline 파이프라인

```mermaid
flowchart LR
  Live[demo live A+B+F]
  Rec[record_fusion_bag.sh]
  Bag[(rosbag2)]
  Proj[project_lidar_to_image.py]
  Gate[run_wbs_s2_projection_gate.sh]
  Mp4[demo.mp4]
  Web[app.py MP4 tab]

  Live --> Rec --> Bag --> Proj --> Mp4
  Gate --> Mp4
  Mp4 --> Web
```

**live Web BEV와 분리** — MP4는 bag 재생·투영 결과물.

---

## bag 녹화

[`record_fusion_bag.sh`](../../dev/tsync-lab/scripts/record_fusion_bag.sh):

| 모드 | env | 용도 |
|------|-----|------|
| stamp-only | 기본 | cam/lidar stamp 분석 |
| projection | `PROJECTION_BAG=1` | 투영용 (stamp_adj 포함) |

demo **기동 중** 녹화. Web `/fusion` 탭 닫기 권장 (부하).

산출: `~/bags/fusion_hand_*` · 경로 `/tmp/fusion_bag_last_path.txt`

---

## 투영 스크립트 `[python]`

[`project_lidar_to_image.py`](../../dev/tsync-lab/scripts/project_lidar_to_image.py):

| 입력 | 설명 |
|------|------|
| `--bag` | rosbag2 경로 |
| `--extrinsics`, `--calib` | 공간 정합 |
| `--out-dir`, `--mp4-out` | PNG + MP4 |

§4 옵션:

- `--voxel-size 0.2` — offline downsample (선택)
- FOV crop — `lidar_fov` 와 동일 box
- overlay cap 8000 pts

---

## projection gate

[`run_wbs_s2_projection_gate.sh`](../../dev/fusion-ui/scripts/run_wbs_s2_projection_gate.sh):

| Pass | 기준 |
|------|------|
| PNG | ≥ 3장 |
| skip_ratio | < 5% |
| MP4 | 존재, duration ≥ ~9s |

산출: [`docs/reports/s2_projection_gate.json`](../reports/s2_projection_gate.json), [`demo.mp4`](../reports/projection/demo.mp4)

**현재 baseline:** skip **3.16%**, MP4 **9.2s** — PASS

---

## Web에 MP4 연결

launch 기본:

```
projection_mp4:=docs/reports/projection/demo.mp4
```

`app.py` — `/api/projection`, `/projection/demo.mp4`  
[`fusion_sync.html`](../../ros2-4cam/web_dashboard/templates/fusion_sync.html) — MP4 탭 5s poll

---

## bag gate

[`check_fusion_bag_gate.py`](../../dev/fusion-ui/scripts/check_fusion_bag_gate.py):

- `/camera0/image_raw`, `/rslidar_points` count OK
- 산출: `s2_bag_gate.json`

---

## §4 회귀 (NO4)

```bash
BAG=/home/nx/bags/fusion_hand_20260703_151702 \
  SKIP_PROFILE=1 dev/fusion-ui/scripts/run_wbs_s4_week3_gate.sh
```

튜닝 후 skip_ratio **≤ baseline ±0.5%p** 확인.

---

## 정본 링크

- [fusion-plan-b-runbook.md §8.2](../fusion-plan-b-runbook.md) (투영 절차)
- [verify.md §7](../fusion-vendor-pack/verify.md)

---

## 다음에 읽을 소스 (3개)

1. [`dev/tsync-lab/scripts/record_fusion_bag.sh`](../../dev/tsync-lab/scripts/record_fusion_bag.sh)
2. [`dev/tsync-lab/scripts/project_lidar_to_image.py`](../../dev/tsync-lab/scripts/project_lidar_to_image.py)
3. [`dev/fusion-ui/scripts/run_wbs_s2_projection_gate.sh`](../../dev/fusion-ui/scripts/run_wbs_s2_projection_gate.sh)

**다음 문서:** [06-performance-wbs4.md](06-performance-wbs4.md)

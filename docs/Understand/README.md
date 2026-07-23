# Understand — 2시간 코드 이해 가이드

**대상:** 본인 + 개발자 동료  
**목적:** sensing-grabber fusion 데모의 **구성·흐름·수정 포인트**를 2시간에 집중 이해  
**정본(운영):** [fusion-nuvo-demo-runbook.md](../fusion-nuvo-demo-runbook.md) · [fusion-launch-topic-spec.md](../fusion-launch-topic-spec.md)

Understand는 runbook을 **대체하지 않습니다**. “왜 이렇게 연결됐는지”와 “어디를 고치면 되는지”에 집중합니다.

---

## 2시간 로드맵 (4 × 30분)

| Block | 시간 | 읽을 문서 | 한 줄 목표 |
|-------|------|-----------|------------|
| **1** | 0–30분 | [01-big-picture](01-big-picture.md) → [02-boot-and-launch](02-boot-and-launch.md) | Step 0/1로 **무엇이 기동**되는지 |
| **2** | 30–60분 | [00-glossary](00-glossary.md) 일부 → [03-sensor-to-monitor](03-sensor-to-monitor.md) | cam/lidar → **sync_status** 흐름 |
| **3** | 60–90분 | [04-web-fusion-ui](04-web-fusion-ui.md) → [05-bag-and-projection](05-bag-and-projection.md) | **Web·bag MP4** 경로 |
| **4** | 90–120분 | [06-performance-wbs4](06-performance-wbs4.md) → [07-code-map](07-code-map.md) | §4 성능·**코드 역색인** |

```mermaid
flowchart LR
  B1["Block1\n01+02"]
  B2["Block2\n03"]
  B3["Block3\n04+05"]
  B4["Block4\n06+07"]
  B1 --> B2 --> B3 --> B4
```

---

## Track 2 — Core Source (2.5–3시간)

Track 1으로 **구성·운영**을 이해한 뒤, **핵심 소스**를 함수·시퀀스 단위로 읽습니다.

| Block | 시간 | 읽을 문서 | 한 줄 목표 |
|-------|------|-----------|------------|
| **T2-0** | 0–20분 | [08-core-source-roadmap](08-core-source-roadmap.md) | Track1↔**첫 소스 파일** 매핑 |
| **T2-1** | 20–50분 | [09-launch-orchestration](09-launch-orchestration.md) | shell→launch **4덩어리** |
| **T2-2** | 50–95분 | [10-camera-sync-monitor](10-camera-sync-monitor.md) | C++ **캡처·publishStatus** |
| **T2-3** | 95–140분 | [11-web-app-pipeline](11-web-app-pipeline.md) | **스레드·BEV·MJPEG** |
| **T2-4** | 140–170분 | [12-projection-gates-scripts](12-projection-gates-scripts.md) | bag MP4·**profile/gate** |

```mermaid
flowchart LR
  T1["Track1\n01-07"]
  T2["Track2\n08-12"]
  T1 --> T2
```

---

## 문서 색인

| 파일 | 내용 |
|------|------|
| [00-glossary.md](00-glossary.md) | BEV, drop, gate, stamp_adj 등 용어 |
| [01-big-picture.md](01-big-picture.md) | 시스템 1장 구성도 |
| [02-boot-and-launch.md](02-boot-and-launch.md) | Step 0/1, launch 트리 |
| [03-sensor-to-monitor.md](03-sensor-to-monitor.md) | 센서 → monitor, drop 정의 |
| [04-web-fusion-ui.md](04-web-fusion-ui.md) | Flask `/fusion`, CPU 병목 |
| [05-bag-and-projection.md](05-bag-and-projection.md) | bag → MP4 offline |
| [06-performance-wbs4.md](06-performance-wbs4.md) | 프로파일·튜닝·gate |
| [07-code-map.md](07-code-map.md) | 기능 → 파일 역색인 |
| [08-core-source-roadmap.md](08-core-source-roadmap.md) | Track 2 진입·모듈 구성도 |
| [09-launch-orchestration.md](09-launch-orchestration.md) | launch·shell 시퀀스 |
| [10-camera-sync-monitor.md](10-camera-sync-monitor.md) | CameraManager·monitor C++ |
| [11-web-app-pipeline.md](11-web-app-pipeline.md) | app.py 스레드·BEV·MJPEG |
| [12-projection-gates-scripts.md](12-projection-gates-scripts.md) | offline 투영·profile/gate |

---

## 학습 체크리스트 (세션 후 직접 적기)

Block마다 끝나면 한 줄로 답해 보세요.

- [ ] **Block 1:** Step 0과 Step 1의 차이는?
- [ ] **Block 2:** `lidar_drop: true`는 무엇을 의미하는가?
- [ ] **Block 3:** live BEV와 bag MP4는 어디서 만들어지는가?
- [ ] **Block 4:** drop_ratio 12%인데 Hz 10인 이유는?

**Track 2 (소스 코드):**

- [ ] **T2-2:** `publishStatus()`는 Hz·drop·Δt 중 무엇을 계산하는가?
- [ ] **T2-3:** BEV JPEG는 `_lidar_bev_worker`에서 만드는가?
- [ ] **T2-1:** launch에서 `app.py` 경로는 `_resolve_web_app()`으로 정해지는가?
- [ ] **T2-4:** bag MP4(`project_lidar_to_image.py`)와 live overlay(`ProjectionEngine`) 분기는?

---

## 빠른 진입 (데모 실행)

```bash
# Step 0 (재부팅·카메라 연결 후 1회, sudo)
sudo ~/works/sensing-grabber/dev/fusion-ui/scripts/nuvo_hw_bootstrap.sh --ptp enp0s31f6 P2P

# Step 1
export ROS_DOMAIN_ID=0
~/works/sensing-grabber/dev/fusion-ui/scripts/start_fusion_demo.sh
```

브라우저: `http://<host>:8080/fusion`

---

## 수정 난이도 태그

| 태그 | 의미 |
|------|------|
| `[env]` | 환경변수·launch 인자만 |
| `[python]` | Python 수정, colcon 불필요( web app 경로 sync 필요할 수 있음) |
| `[cpp+colcon]` | C++ 수정 + `colcon build` |

---

## 다음 단계 (Track 1·2 이후)

- **Track 2:** [08-core-source-roadmap.md](08-core-source-roadmap.md)부터 소스 추적
- extrinsic 튜닝: `extrinsics.yaml`, `run_wbs_s2_extrinsic_tune.sh`
- NUVO 실장비: runbook §8.5, `s4_profile_*.json` 비교
- GPU 경량화: [06-performance-wbs4.md](06-performance-wbs4.md) “향후” 절

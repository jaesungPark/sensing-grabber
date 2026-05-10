# 05 — 캡처 시점 정렬 (CoaxCapture ↔ LiDAR 시간 정합)

**LiDAR 포인트클라우드**와 **CoaxCapture(V4L2) 프레임**을 같은 시간축에서 비교·퓨전하려면, “언제 찍혔는가”의 정의를 맞추는 작업이 필요합니다.  
이 문서는 **이해 → 준비 → 진행 → 확인** 순으로 정리합니다. **PTP·시스템 시계**는 수단으로 포함합니다.

**관련 문서:** [00-timestamp-and-image.md](00-timestamp-and-image.md), [04-rslidar-sdk-quick-start-summary.md](04-rslidar-sdk-quick-start-summary.md), [plan/sensor-fusion-prep.md](../plan/sensor-fusion-prep.md)

**CoaxCapture 스크립트(저장소):** `CoaxCapture-CCG3-main/Driver/bash/pcie_init_card0.sh`, `timesync_pc_ptp.sh`, `timesync_ptp_master.sh`, `ptp_master_fix.sh`

---


## 1. ptp4l 로그 값 해석 (예시)

아래는 **캡처 보드가 PC(USB 이더넷)를 PTP 그랜드마스터로 잡은 뒤** 흔히 보이는 형태입니다.

```text
master offset     -86553 s2 freq    +369 path delay    110529
master offset    -127277 s2 freq   -3831 path delay    110529
...
master offset    -116236 s2 freq   -3261 path delay    106737
```

| 필드 | 단위·의미 | 위 로그에서의 판단 |
|------|------------|-------------------|
| **master offset** | 나노초(ns). 슬레이브 시계와 마스터 시계의 **추정 오차**. | 약 **-84 ~ -127 µs** 수준에서 변동. 이전에 보던 **수 ms**대보다 **한 단계 좋은 동기**로 보면 된다. 부호는 마스터 대비 슬레이브가 앞/뒤인지에 따른 것으로, **절대값과 안정성**이 더 중요하다. |
| **path delay** | ns, **왕복 지연의 절반**에 해당하는 경로 지연 추정. | **~107–110 µs**로 비교적 **안정**이면 링크·측정이 정상에 가깝다. |
| **s2** | 서보(PLL) 상태 표시 중 하나. | 동기 루프가 **추적 중**인 단계로 이해하면 된다(환경·버전에 따라 세부 의미는 `ptp4l` 문서 참고). |
| **freq** | 주파수 보정(추적). | 오프셋을 줄이기 위한 **빠른 조정**으로 보면 된다. |

**정리:** PC를 **캡처 망 인터페이스(`enx…`, 192.168.2.x)** 에서 PTP 마스터로 두었을 때, 슬레이브 로그가 위와 같다면 **PTP 링크 동기는 실용적으로 양호한 구간**에 들어온 것으로 본다.  
다만 **V4L2에 찍히는 타임스탬프**가 PTP 시계와 1:1로 연결되는지는 **드라이버·`timestamp_src` 설정** 별도 확인이 필요하다([00](00-timestamp-and-image.md) 참고).

---

## 2. 이해해야 할 것 (개념)

1. **하드웨어 동기**  
   PPS·Fsync·외부 트리거 등으로 **셔터/스캔 위상**을 맞추는 층. IP와 별개인 경우가 많다.

2. **클럭 동기(PTP / NTP / GPS UTC)**  
   장치와 PC가 **같은 “초”의 기준**을 공유하는 층. PTP는 **이더넷 세그먼트 단위**로 동작하므로, **캡처 보드와 직결·동일 L2**인 NIC에서 마스터를 올려야 한다.

3. **타임스탬프 의미**  
   - CoaxCapture: V4L2 `DQBUF`의 `ts-monotonic` / `ts-src-eof` 등 → **무엇의 시각인지** 한 문장으로 확정할 것.  
   - LiDAR: ROS `PointCloud2.header.stamp` → **센서 시계·수신 시각·PTP** 중 무엇인지 드라이버/설정과 대조.

4. **정합의 목표**  
   퓨전에서 쓰는 **단일 타임라인**으로 바꿀 때 **고정 오프셋 + 허용 가능한 지터**로 모델링할 수 있으면 된다. 롤링 셔터·EOF 스탬프는 **완벽한 “광자 시각”**과 다를 수 있다.

---

## 3. 준비 (체크리스트)

| 항목 | 내용 |
|------|------|
| **네트워크** | LiDAR: `192.168.1.x` 등 **내장 NIC**. 캡처 카드: **USB 이더넷 등 별도 NIC**로 `192.168.2.x`. PTP 마스터는 **캡처와 같은 링크의 인터페이스**에 둔다. |
| **PC PTP 마스터** | `sudo ./timesync_ptp_master.sh <캡처망_IF>` 예: `enx8cae4ceb16d6`. LiDAR 망(`enp0s31f6`)만 마스터로 두면 캡처 보드는 PTP를 못 받는다. |
| **보드 쪽 PTP** | 슬레이브 로그에 **외부 GM 선택·SLAVE·offset 수렴**이 보이는지 확인. |
| **초기화 스크립트** | [pcie_init_card0.sh](../CoaxCapture-CCG3-main/Driver/bash/pcie_init_card0.sh): `timestamp_src`(예: fsync=1), `card_trigger_signal_mode`, `camera_triger_delay[]`가 **의도와 일치**하는지. (지연 전부 0이면 [delay_verify_4ch](00-timestamp-and-image.md)는 “90° 간격 기대”와 맞지 않아 FAIL이 될 수 있음.) |
| **LiDAR** | `config.yaml` 모델·포트, 시간 동기 옵션(PTP 등) 매뉴얼 대조. |
| **단일 타임라인 문장** | [sensor-fusion-prep.md](../plan/sensor-fusion-prep.md) “공통” 항목처럼, 카메라 ts ↔ LiDAR ts ↔ GPS/PPS를 맞출 **오프셋 측정 절차**를 팀에서 3~4문장으로 고정해 둔다. |

---

## 4. 진행 순서 (권장)

1. **캡처 링크만**  
   `ping` 캡처 보드 IP → PC에서 PTP 마스터를 **캡처용 IF**에만 바인딩 → 보드 `ptp4l` 로그로 **SLAVE·offset·path delay** 확인.

2. **V4L2 타임스탬프 의미**  
   `v4l2-ctl --verbose` 등으로 `ts-src-*` 확인. `timestamp_src` 변경 시 어떻게 바뀌는지 기록.

3. **다채널 상대 지연**  
   [delay_verify_4ch](00-timestamp-and-image.md) + `pcie_init`의 `camera_triger_delay`를 **같은 숫자**로 맞춰 PASS 조건을 문서화.

4. **LiDAR 스트림**  
   ROS에서 `/rslidar_points`의 `header.stamp`와 Hz 안정성 확인.

5. **공통 기준(오프셋)**  
   PPS·동기 LED·짧은 동시 bag 등으로 **한 번 측정한 오프셋**을 기록해 퓨전 파이프라인에 반영.

6. **기하**  
   시간이 맞아도 Extrinsic이 틀리면 겹치지 않으므로, 타깃 기반 캘리브는 별도 일정.

---

## 5. 확인 방법 (증거)

| 확인 | 방법 |
|------|------|
| PTP | `master offset` **µs~수백 µs** 수준으로 변동, `path delay` **안정**; 장기간 드리프트 모니터링. |
| 프레임 주기 | `v4l2-ctl --stream-mmap`에서 **delta·fps**가 설정과 일치. |
| 채널 간 지연 | `delay_verify_4ch` PASS + 필요 시 `--save`·manifest. |
| LiDAR | `ros2 topic hz /rslidar_points`, `echo --once`로 stamp·frame_id. |
| 교차 정합 | 짧은 `ros2 bag record`에 이미지(또는 메타)+LiDAR+GPS 시간 토픽 → 오프셋·지터 통계. |

---

## 6. 진행할 방향 요약 (액션 아이템)

- [ ] PTP: PC 마스터 **인터페이스 = 캡처 보드와 동일 이더넷 세그먼트**로 고정하고, 보드 로그에 **외부 GM + SLAVE** 유지.
- [ ] `pcie_init_card0.sh`: **`timestamp_src`·트리거 모드·`camera_triger_delay`** 를 목표(동시 / 90° 분할)에 맞게 확정하고, `delay_verify_4ch` 인자와 일치.
- [ ] **V4L2 타임스탬프 정의**를 한 문장으로 문서화(절대/단조, EOF/sof 등).
- [ ] LiDAR: **스탬프 기준**(센서/호스트/PTP) 매뉴얼·실측으로 확정.
- [ ] **오프셋 1회 측정** 절차를 [sensor-fusion-prep.md](../plan/sensor-fusion-prep.md)와 맞춰 유지.
- [ ] (선택) LiDAR도 PTP를 쓸 경우: **별도 링크/설정**—한 `ptp4l`로 두 서브넷을 동시에 처리하지 않는다.

---

## 7. 관련 dev 문서 인덱스

| 문서 | 역할 |
|------|------|
| [00-timestamp-and-image.md](00-timestamp-and-image.md) | V4L2 ts·delay_verify·Raw 저장 |
| [02-rslidar_sdk.md](02-rslidar_sdk.md) | LiDAR 워크스페이스·빌드 |
| [03-rslidar-start-rviz.md](03-rslidar-start-rviz.md) | launch·토픽·bag |
| [04-rslidar-sdk-quick-start-summary.md](04-rslidar-sdk-quick-start-summary.md) | 비개발자용 요약 |
| **05-capturetime-sync.md** (본 문서) | Coax ↔ LiDAR **시간 정합** 가이드 |
| [06-pc-ptp-master-no-sync-box.md](06-pc-ptp-master-no-sync-box.md) | Time Sync Box 없이 `timesync_ptp_master.sh`로 PTP 쓰기 (비전문가용) |
| [07-capturetime-sync-check-step.md](07-capturetime-sync-check-step.md) | GPS/PTP/TTL **A·B·C 층**과 **단계별 이해·점검 순서** |

이 문서는 측정값이 바뀔 때마다 **로그 예시·PASS 조건·오프셋 숫자**만 갱신하면 된다.

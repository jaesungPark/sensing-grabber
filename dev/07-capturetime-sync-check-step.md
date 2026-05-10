# 07 — 캡처·LiDAR 시간 정합: 이해 순서와 점검 단계

Airy 매뉴얼(v1.3 등)에서 **시간 동기**는 크게 **GPS, PTP, gPTP** 세 가지로 나뉩니다. **카메라 트리거(TTL)** 는 이와 **별 층**으로 이해하면 헷갈림이 줄어듭니다.

**참고 문서:** [05-capturetime-sync.md](05-capturetime-sync.md), [06-pc-ptp-master-no-sync-box.md](06-pc-ptp-master-no-sync-box.md), [00-timestamp-and-image.md](00-timestamp-and-image.md)  
**매뉴얼:** [lidar-check/Airy_userguide_v1.3.txt](../lidar-check/Airy_userguide_v1.3.txt) (섹션 2.5.5 Time Synchronization Method)

---

## 1. 먼저 나눠 두어야 할 것 (한 번에 “전부 일치”로 가지 말 것)

| 층 | 하는 일 | GPS PPS | PTP | TTL(SYNC_OUT) |
|----|---------|---------|-----|----------------|
| **A. “몇 시” 기준** | LiDAR·PC 내부 시계가 **UTC/공통 축**에 서 있게 함 | LiDAR에 GPS UART + PPS | LiDAR가 **이더넷**으로 PTP 슬레이브 | 직접 관여 안 함 |
| **B. “지금 찍어”** | 카메라 셔터가 LiDAR **한 바퀴** 등과 맞물리게 함 | (보통) 아님 — 1 Hz라 프레임율과 다름 | 아님 — 네트워크만으로 셔터를 동시에 못 잡음 | **SYNC_OUT 등 → 캡처 카드** |
| **C. 소프트웨어 스탬프** | ROS·V4L2 메시지의 `stamp` 해석 | A가 잘되면 **의미 있는 절대시각**에 가까워짐 | A와 같이 쓰면 **같은 도메인** 가능 | B가 잘되면 **같은 물리 순간**에 가까워짐 |

**정리**

- **“모든 센서 타임스탬프를 한 번에 일치”**부터 시작하면 변수가 너무 많다.
- **A(시계) → B(트리거) → C(스탬프 해석/보정)** 순으로 **한 층씩** 잡는 접근이 낫다.

---

## 2. GPS+PPS vs PTP — “뭘 써야 하나?”가 아니라 “뭘 먼저?”

매뉴얼상 LiDAR **시간 동기 모드**는 **GPS / PTP / gPTP 중 선택**에 가깝다(동시에 여러 개를 섞는 설명은 주로 **설정 전환** 맥락).

### GPS + PPS

- **역할:** LiDAR 내부 시간을 **위성 기준 초**에 맞춤.
- **카메라 10 Hz 트리거**와는 **주파수가 다름**(PPS는 1 Hz).
- **“UTC로 포인트클라우드 시간을 읽고 싶다”** 쪽에 유리.

### PTP / gPTP

- **역할:** **이더넷으로 연결된** 장치끼리 **같은 PTP 도메인**에서 시계 맞춤.
- **PC–그래버**처럼 **같은 L2 링크**에서 의미가 크다. LiDAR가 **PTP 슬레이브**로 PC(또는 GM)에 붙는 구성이면 LiDAR도 그 축에 설 수 있다.
- 그래도 **카메라 셔터를 LiDAR 회전에 묶는 것**은 **별도 TTL**이 일반적이다.

### 실무적 선택

| 목표 | 우선 검토 |
|------|-----------|
| 절대시각·로그·융합 후처리 | **GPS + PPS**로 LiDAR(및 가능하면 **PC chrony**)부터 |
| 이더넷만으로 LiDAR·호스트 시계 정렬 | LiDAR가 PTP를 지원하고 **같은 L2에 GM**이 있으면 **PTP** 추가 검토 |
| 한 바퀴(10 Hz)와 카메라 정렬 | **SYNC_OUT → 캡처 카드** + `pcie_init` **외부 입력 Hz 10** 등 |

**GPS·PTP는 서로 배타라기보다 역할이 다르다.**

---

## 3. 추천 학습·진행 순서 (하나씩 이해)

### 3.1 이더넷만

- `rslidar_sdk`로 포인트만 **안정적으로** 받기.
- `config.yaml`의 `use_lidar_clock` / `ts_first_point`가 **스탬프**에 미치는 것만 확인.

### 3.2 LiDAR “시계”만 (A층)

- **GPS 모드:** 전원 박스 GPS 단자, GPRMC + PPS, 매뉴얼 **타이밍·전압**.
- **또는 PTP 모드:** LiDAR 웹/매뉴얼에서 PTP 켜고, **같은 링크에 GM** 있는지 확인.

**목표:** DIFOP/포인트 **시간 필드**가 기대하는 UTC·연속성인지.

### 3.3 카메라 트리거만 (B층)

- 캡처 카드에 **GPS PPS**를 넣던 경우 **잠시 분리**하고, **SYNC_OUT1 → 외부 트리거**만으로 프레임이 나오는지 시험.

**목표:** **10 Hz**, 드롭 없음. (레벨·GND는 캡처 카드·LiDAR 매뉴얼 준수.)

### 3.4 동시에 돌리기

- **GPS로 LiDAR 시계** + **SYNC_OUT으로 카메라**.
- **공통 GND**, **같은 트리거 입력에 1 Hz(PPS)와 10 Hz 동시 입력 금지** 등 배선 규칙 준수.

### 3.5 C층 — 스탬프를 한 축으로 모으기

- 짧은 **ros2 bag**으로 LiDAR `header.stamp` vs V4L2 타임스탬프 **차이 통계**.
- **고정 오프셋**·`timestamp_src` 의미를 [00](00-timestamp-and-image.md)처럼 **한 문장으로 문서화**.

---

## 4. 질문에 대한 직답

**“GPS PPS로 가야 하나, PTP로 가야 하나?”**

→ **목적이 다르다.** UTC·초 단위 정합은 **GPS + PPS**(또는 PC까지 chrony)가 직관적이고, **이더넷만 있는 장치 간 시계**는 **PTP**가 맞다. **카메라 트리거**는 둘 다 **대체재가 아니며**, 보통 **TTL(SYNC_OUT)** 이다.

**“모든 센서 타임스탬프 일치부터 해야 하나?”**

→ **아니다.** 먼저 **각 센서가 단독으로** 의미 있는 데이터·트리거를 내는지 확인한 뒤, **마지막에** 스탬프를 한 타임라인으로 보정하는 편이 디버깅이 쉽다.

---

## 5. 관련 dev 문서

| 문서 | 역할 |
|------|------|
| [05-capturetime-sync.md](05-capturetime-sync.md) | Coax ↔ LiDAR 시간 정합 절차·PTP 로그·체크리스트 |
| [06-pc-ptp-master-no-sync-box.md](06-pc-ptp-master-no-sync-box.md) | PC PTP 마스터·Time Sync Box 비교 |
| **07-capturetime-sync-check-step.md** (본 문서) | **A/B/C 층**과 **단계별 학습 순서** |
| [plan/sensor-fusion-prep.md](../plan/sensor-fusion-prep.md) | 센서별 선행 준비 한 장 요약 |

본 문서는 절차가 바뀔 때 **3절 단계**와 표만 갱신하면 된다.

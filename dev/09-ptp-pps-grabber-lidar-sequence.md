# 09 — PTP·PPS·그래버·라이다: 흐름 비교와 아주 쉬운 시퀀스

**읽는 목적:** 지금 확인된 구성(PC PTP 마스터 → 그래버 슬레이브, GPS **PPS**로 캡처 카드 **외부 트리거**)에서 **무엇이 전기 신호이고 무엇이 네트워크 패킷인지** 구분하고, **에스유엠(SUE)류 설명**과 **라이다 트리거·PTP 시간축**으로 바꿀 때 무엇이 같은지 다른지 비교한다.

**연계 문서:** [05-capturetime-sync.md](05-capturetime-sync.md), [06-pc-ptp-master-no-sync-box.md](06-pc-ptp-master-no-sync-box.md), [07-capturetime-sync-check-step.md](07-capturetime-sync-check-step.md), [08-pc-master-lidar-slave-ptp-sync.md](08-pc-master-lidar-slave-ptp-sync.md)  
**코드 참고:** [pcie_init_card0.sh](../CoaxCapture-CCG3-main/Driver/bash/pcie_init_card0.sh), [timesync_ptp_master.sh](../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/timesync_ptp_master.sh), [automotive-master.cfg](../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/automotive-master.cfg)

---

## 1. 한 장으로: “시계”와 “지금 찍어”는 다르다

| 줄기 | 하는 일 (비유) | 지금 구성에서 대략 무엇? |
|------|------------------|-------------------------|
| **A. 시계 맞추기** | “지금 몇 시냐”를 **네트워크**로 맞춤 | PC가 **PTP 마스터**, 그래버(및 나중 라이다)가 **PTP 슬레이브** → **같은 PTP 도메인** 안에서 시각 축 정렬 |
| **B. 셔터 맞추기** | “**지금** 찍자”를 **전선 한 가닥**으로 알림 | 그래버 **외부 트리거** 모드 + **1 Hz** 같은 **외부 입력** → 실무에서는 **GPS 모듈의 PPS(초당 1번 펄스)** 를 물리 핀에 연결하는 경우가 많음 |
| **C. 프레임에 찍힌 시간** | 버퍼/드라이버가 붙이는 **타임스탬프** | `pcie_init_card0.sh`의 **`timestamp_src`** 등으로 **fsync·vsync** 중 무엇을 쓸지 결정(설정값 `1` = fsync) |

**정리:** **PPS는 NMEA 문장이 아니라 전기 펄스**이다. CuteCom에 보이는 `$GNRMC` 같은 문자열과는 **다른 줄기(B)** 이다.  
**PTP는 A줄기**이며, **“PPS로 캡처가 된다”**는 것은 보통 **B줄기(외부 트리거 핀에 1PPS가 들어온다)** 를 뜻한다.

---

## 2. 현재 확인된 흐름 (시퀀스, 아주 쉽게)

아래는 **논리 순서**이다. 실제 시작 순서는 운영 스크립트에 맞추면 된다.

```mermaid
sequenceDiagram
    participant GPS as GPS모듈
    participant PPS as PPS핀_전기
    participant PC as PC_시계
    participant PTP as PTP마스터_ptpd_ptp4l
    participant Eth as 이더넷
    participant GB as 그래버보드
    participant CAM as 카메라

    Note over GPS,PPS: B줄기_물리
    GPS->>PPS: 매초_짧은펄스_1PPS
    PPS->>GB: 외부트리거입력
    GB->>CAM: 노출_또는_캡처_타이밍

    Note over PC,Eth: A줄기_네트워크
    PC->>PTP: 마스터로_동작
    PTP->>Eth: PTP패킷
    Eth->>GB: 슬레이브로_시간_따라감
```

**`pcie_init_card0.sh`가 말해 주는 것(발췌):**

- `card_trigger_signal_mode "3"` → **외부 트리거** ([pcie_init_card0.sh](../CoaxCapture-CCG3-main/Driver/bash/pcie_init_card0.sh) 56–57행 근처).
- `card_external_signal_input_fps "1" Hz` → 외부 신호가 **1 Hz**로 설정(전형적인 **PPS와 같은 주파수**).
- 주석의 `camera_pps_ptpmode` → **PPS 유무 + PTP 마스터/슬레이브 조합**을 카드 쪽에서 나누는 옵션(현재 파일에서는 주석 처리됨; 보드·펌웨어 매뉴얼과 함께 해석).

즉 **“외부 트리거 = 반드시 PPS만”**이라고 단정할 수는 없지만, **1 Hz 외부 입력 + GPS 동기 구성**이면 실무적으로 **PPS 라인**인 경우가 대부분이다.

---

## 2.1 라이다 추가 시 시퀀스 (두 가지 구성)

같은 그림( A = 네트워크 시계, B = 전기 트리거 )을 유지한다. **라이다가 들어오면 바뀌는 “선”만** 다르다.

| 구분 | **구성 1** | **구성 2** |
|------|------------|------------|
| **B줄기(촬영 타이밍)** | 지금과 같이 **GPS → PPS → 그래버** | **라이다 SYNC_OUT(TTL) → 그래버** (PPS 대신 또는 별도 실험) |
| **A줄기(시계)** | PC PTP 마스터 → **이더넷으로 그래버 + 라이다** 둘 다 슬레이브 | 동일 |
| **한 줄 요약** | “**언제 찍을지**”는 여전히 **1초 PPS**, “**몇 시 축**”에 라이다 포함 | “**언제 찍을지**”를 **라이다 회전/동기 펄스**에 맞춤, “**몇 시 축**”은 PTP |

### 구성 1 — PPS 트리거 유지 + 라이다만 PTP 슬레이브로 추가

- **배선:** GPS **PPS → 그래버 외부 트리거**(기존). PC(또는 스위치) **이더넷 → 그래버**, **같은 L2 망으로 라이다**.
- **의미:** 카메라는 **여전히 초당 1번(또는 설정한 1 Hz)** 에 맞춰 찍고, **포인트클라우드 타임스탬프**는 **그래버·라이다**가 **같은 PTP 도메인**을 보도록 맞춘다.

```mermaid
sequenceDiagram
    participant GPS as GPS모듈
    participant PPS as PPS핀_전기
    participant PC as PC_시계
    participant PTP as PTP마스터
    participant Eth as 이더넷
    participant GB as 그래버보드
    participant CAM as 카메라
    participant Lidar as 라이다

    Note over GPS,PPS: B줄기_기존과동일
    GPS->>PPS: 매초_1PPS
    PPS->>GB: 외부트리거입력
    GB->>CAM: 캡처_타이밍

    Note over PC,Lidar: A줄기_라이다참여
    PC->>PTP: 마스터로_동작
    PTP->>Eth: PTP패킷
    Eth->>GB: 슬레이브_시간_따라감
    Eth->>Lidar: 슬레이브_시간_따라감
```

### 구성 2 — 라이다 SYNC(TTL)로 그래버 트리거 + 둘 다 PTP로 시계 맞춤

- **배선:** **라이다 SYNC_OUT → 그래버 외부 트리거** (전압·임피던스는 매뉴얼대로). **이더넷**은 구성 1과 같이 PC 마스터 → 그래버·라이다.
- **의미:** “**지금 찍어**”의 기준이 **GPS 초펄스**가 아니라 **라이다가 내는 동기 펄스**가 된다. **초당 프레임 수**는 `card_external_signal_input_fps` 등을 **라이다 SYNC 주파수**에 맞게 다시 잡아야 한다(1 Hz 고정이 아님).
- **GPS:** 위치·UTC 문자열용으로만 쓰거나 생략 가능; **시계 축(A)** 은 PTP가 담당.

```mermaid
sequenceDiagram
    participant PC as PC_시계
    participant PTP as PTP마스터
    participant Eth as 이더넷
    participant Lidar as 라이다
    participant Sync as SYNC핀_TTL
    participant GB as 그래버보드
    participant CAM as 카메라

    Note over PC,Eth: A줄기_네트워크
    PC->>PTP: 마스터로_동작
    PTP->>Eth: PTP패킷
    Eth->>GB: 슬레이브_시간_따라감
    Eth->>Lidar: 슬레이브_시간_따라감

    Note over Lidar,CAM: B줄기_라이다가_트리거원
    Lidar->>Sync: 스캔동기_SYNC펄스
    Sync->>GB: 외부트리거입력
    GB->>CAM: 캡처_타이밍
```

**구성 1 vs 2 빠른 선택:**  
“**초 단위로 카메라만 맞추면 된다**”면 **구성 1**이 단순하다. “**라이다 한 바퀴(또는 한 프레임)와 카메라 노출을 한 펄스에 맞추고 싶다**”면 **구성 2**를 검토한다(여전히 **µs까지는 측정으로 검증**).

---

## 3. `timesync_ptp_master.sh` 안의 ptpd vs ptp4l (비교)

| 모드 인자 | 동작 프로그램 | 한 줄 설명 |
|-----------|---------------|------------|
| **E2E** (기본) | **`ptpd`** `-M -E` | 비교적 단순한 **1588 마스터**. **End-to-End** 지연 측정 방식. |
| **P2P** | **`ptpd`** `-M -P` | 같은 1588이지만 **Peer-to-Peer** 지연 측정 방식. |
| **gPTP** | **`ptp4l`** + `automotive-master.cfg` | **linuxptp**. **802.1AS에 가까운 프로파일**(L2, P2P 등 설정 파일에 명시). |

**E2E vs P2P (아주 쉽게):**  
둘 다 “네트워크로 시계를 맞춘다”는 같고, **왕복 지연을 재는 수학 방식**이 다르다. **같은 도메인 안에서는 보통 한 가지만** 통일(마스터·슬레이브·라이다 웹 설정이 **같은 쪽**이어야 함).

**gPTP:** “자동차·TSN에서 많이 쓰는 **더 엄격한 규칙 묶음** + **이더넷 L2** 위주”에 가깝다. **하드웨어 타임스탬프**를 기대하는 경우가 많다.

---

## 4. `automotive-master.cfg`는 무엇인가 (Layer “맞추기”와의 관계)

- **역할:** `ptp4l`이 읽는 **설정 묶음**이다. **OSI 3층·4층을 따로 ‘조립’한다**기보다, **IEEE 802.1AS / Automotive 프로파일 예제**에 맞춰 **어떤 MAC 주소·L2 전송·P2P·BMCA 동작**을 쓸지 정해 둔 것이다.
- **예시 속성:** `network_transport L2`, `delay_mechanism P2P`, `transportSpecific 0x1`, `ptp_dst_mac …` 등 → **“이더넷 프레임으로 PTP 계열을 보낸다”**는 뜻에 가깝다 ([automotive-master.cfg](../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/automotive-master.cfg)).
- **라이다(Airy)와의 관계:** 라이다 웹에서 **PTP-GPTP** 등을 고르면 **이런 L2·P2P 쪽 설정과 짝**을 맞춰야 한다(상세는 [08](08-pc-master-lidar-slave-ptp-sync.md)).

---

## 5. 에스유엠(SUE)류 설명과의 **비교**(분석 위주)

업체가 흔히 말하는 구조를 한 줄로 나누면 다음과 비슷하다.

| 말하는 내용 | 이 레포에서 대응되는 층 |
|-------------|-------------------------|
| GPS **PPS**로 카메라 **트리거** | 위 **B줄기**(전기) + `pcie_init_card0.sh` **외부 트리거·1 Hz** 설정 |
| PC **PTP 마스터**, 그래버 **슬레이브** | **A줄기** + [timesync_ptp_master.sh](../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/timesync_ptp_master.sh) |
| **ptp4l**로 라이다·카메라 **시간 동기** | **A줄기 확장**: 라이다도 **같은 PTP 도메인**에 넣으면 “시계 축”은 같아짐. **카메라 셔터 각도**까지 PTP만으로 묶는 것은 **별 문제(B)** |
| **마이크로초 단위** | **PTP 잘 잡히면** 시각 오차는 **µs 급**으로 이야기하기 쉬움. 다만 **실제 영상 타임스탬프·지터**는 **카메라·트리거·드라이버**까지 포함한 **전체 측정**이 필요 |

**주의:** “라이다와 카메라가 **완전히 같은 순간**에 노출”을 말하는 경우, 업체는 **PTP(A)** + **TTL/SYNC(B)** 를 **함께** 쓰는 구성을 말하는 경우가 많다([07](07-capturetime-sync-check-step.md)의 표).

---

## 6. “라이다에서 트리거”로 바꾸고 싶을 때 (시퀀스만)

**시퀀스 그림:** 위 **§2.1 구성 2**. (PPS 유지면 **§2.1 구성 1**.)

**시계(A)** 는 그대로: **PC PTP 마스터** → 그래버 + **라이다 이더넷**이 **같은 모드·도메인**이면 [08](08-pc-master-lidar-slave-ptp-sync.md) 순서로 시도.

**셔터(B)** 는 바꿈:

1. 라이다 매뉴얼에서 **SYNC_OUT(또는 동등 TTL)** 핀·전압·주파수 확인.  
2. 그래버 **외부 트리거 입력**이 그 신호를 받을 수 있게 **배선**(지금 PPS가 들어가던 핀 대신 또는 분기·레벨 시프트는 하드웨어 가이드 따름).  
3. `card_external_signal_input_fps` 등을 **라이다 출력 Hz**에 맞게 바꿈(지금의 `"1"` Hz는 **PPS 전용**에 가깝고, 라이다 스캐너는 보통 **수십 Hz**이므로 **설정·배선을 같이 설계**해야 함).  
4. **PTP만으로 “라이다 한 바퀴 = 카메라 한 장”**을 보장한다고 단정하지 말고, **오실로스코프·로그**로 **B줄기**를 검증.

---

## 7. 한 페이지 체크리스트

1. **A(PTP):** 그래버가 슬레이브로 락 걸리는지 먼저 본다.  
2. **B(트리거):** 외부 트리거 모드에서 **실제 핀에 무엇이 들어오는지**(1PPS vs 라이다 TTL)를 도면으로 고정한다.  
3. **C(타임스탬프):** `timestamp_src` 가 **원하는 물리 이벤트**(fsync 등)를 가리키는지 확인한다.  
4. **라이다 추가 시:** **A는 이더넷**, **B는 TTL**로 나눠서 문서·설정을 갱신한다(시퀀스는 **§2.1** 두 구성 중 하나로 고정).

이 문서는 **비교·시퀀스**만 담고, `ptp4l` conf 예시는 [08](08-pc-master-lidar-slave-ptp-sync.md)에 둔다.

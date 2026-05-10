# RoboSense Airy(E1R) gPTP 동기 — Locked까지 (호스트 GM)

비개발자·차기 장비 담당자가 **같은 구성을 재현**할 수 있도록, 호스트 PC를 gPTP 그랜드마스터로 두고 라이다 웹에서 **Time Sync Status = Locked** 까지 맞춘 절차를 정리합니다.

---

## 1. 한 줄 요약

**호스트 PC에서 `linuxptp`의 `ptp4l`을 gPTP 마스터로 띄우고**, 이더넷으로 연결된 **RoboSense Airy** 웹 설정에서 **Time Synchronization Source = PTP-GPTP** 를 선택하면, 진단 화면의 **Time Sync Status** 가 **Locked** 로 바뀔 수 있습니다.

---

## 2. 용어

| 용어 | 의미 |
|------|------|
| **SOP** | Standard Operating Procedure. **“표준 작업 절차” 문서**를 가리키는 말이며, 파일 이름이 반드시 `SOP.pdf` 인 것은 아닙니다. 제품 매뉴얼의 **Time Synchronization** 장과 같은 문서를 따릅니다. |
| **gPTP** | IEEE 802.1AS 계열 **이더넷 L2** 시간 동기. RoboSense 스펙에 **gPTP 지원**이 명시된 경우 이 경로를 사용합니다. |
| **GM** | Grand Master. **시간의 기준이 되는 장비**. 여기서는 **호스트 PC**가 GM 역할을 합니다. |

---

## 3. 사전 조건

- **이더넷**: 라이다와 **직접 연결**하거나, **같은 L2**(스위치 한 홉 등)로 **라이다 ↔ `ptp4l`를 돌리는 NIC** 가 통신해야 합니다. 라우터 너머만으로는 PTP L2가 깨지기 쉽습니다.
- **1000Base-T1** 라이다를 **일반 RJ45 PC**에 붙이는 경우 **T1 ↔ 1000BASE-T 변환기**가 필요합니다. 변환기가 **L2 PTP/gPTP 멀티캐스트를 통과**하지 못하면 라이다는 계속 **UnLock** 일 수 있으므로, **벤더 스펙**을 확인합니다.
- 패키지: **`linuxptp`** (`ptp4l`, 설정 예제 `automotive-master.cfg`).

---

## 4. NIC 확인

문서 예시의 **`eno1`** 은 **예시 이름**입니다. 실제 이름은 다음으로 확인합니다.

```bash
ip -br link
sudo apt-get install ethtool
sudo ethtool -T <인터페이스이름>
```

**`PTP Hardware Clock: N`** 이 보이고 **hardware-transmit / hardware-receive** 가 있으면, **`ptp4l` 에 `-H`(하드웨어 타임스탬프)** 사용을 권장합니다.  
하드웨어 PTP가 없으면 문서·환경에 따라 **`-S`(소프트웨어)** 로 시도합니다.

---

## 5. `ptp4l` 실행

`automotive-master.cfg` 는 **linuxptp 소스의 `configs/`** 또는 **CoaxCapture 트리** 등, 실제로 존재하는 경로를 지정합니다.

**예시 (검증 시 포그라운드 + 로그):**

```bash
cd /path/to/dir/containing/automotive-master.cfg
sudo ptp4l -H -m -i enp0s31f6 -f ./automotive-master.cfg
```

**참고 경로 (본 워크스페이스와 별도 트리):**

- CoaxCapture 예: `~/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/automotive-master.cfg`
- 패키지 설치 시: `dpkg -L linuxptp | grep automotive`

**기대 로그 (정상 기동 시 예):**

- `selected /dev/ptp1 as PTP clock` (번호는 환경마다 다름)
- `port 1: INITIALIZING to MASTER on INIT_COMPLETE` — **이 PC가 GM**

운영 시에는 **`-m`** 으로 로그가 매우 많아지므로, 안정화 후 **`-m` 제거** 또는 **로그 파일로 리다이렉트**를 검토합니다.

---

## 6. CoaxCapture `timesync_ptp_master.sh` 와의 차이

| 구분 | 기존 스크립트 gPTP 분기(예) | RoboSense SOP·Intel류 NIC 권장 |
|------|------------------------------|----------------------------------|
| 타임스탬프 | `-S` (소프트웨어) | `-H` (하드웨어 / PHC) |
| 의미 | 어디서나 동작하기 쉬움 | **NIC가 PTP 하드웨어 시계를 쓸 때** 정밀도·지터에 유리 |

`automotive-master.cfg` 안에 이미 **`network_transport L2`**, **`delay_mechanism P2P`** 가 있으므로, CLI에 **`-P -2`** 를 중복으로 붙이지 않아도 되는 경우가 많습니다.

**스크립트 수정 예 (개념):**

```bash
ptp4l -H -m -i ${NET_DEV} -f ${SCRIPT_DIR}/automotive-master.cfg &
```

백그라운드(`&`) 사용 시 **처음에는 포그라운드로 `-m`** 으로 동작을 확인하는 것이 좋습니다.

---

## 7. 라이다 웹 설정

| 항목 | 설정 값 |
|------|---------|
| **Time Synchronization Source** | **PTP-GPTP** |
| **PTP Domain Number** | **0** (`automotive-master.cfg` 의 domain과 동일하게) |

저장 후 **Diagnostic** 탭에서 **Time Sync Mode / Time Sync Status** 를 확인합니다.

---

## 8. Locked / UnLock

| 표시 | 의미 |
|------|------|
| **UnLock** | gPTP 그랜드마스터와 **동기가 아직 안 잡힘**. GM 미가동, 잘못된 NIC, L2 차단(T1 변환기·방화벽), 도메인 불일치 등을 의심합니다. |
| **Locked** | **동기 완료**. 호스트 `ptp4l` GM과 라이다가 gPTP로 맞춰진 상태로 봅니다. |

**인과 확인 (권장):**

1. `ptp4l` 프로세스를 **종료**합니다.  
2. 라이다 진단이 **UnLock** 으로 돌아가는지 확인합니다.  
3. 다시 같은 명령으로 `ptp4l` 을 띄웁니다.  
4. **다시 Locked** 로 오면, **시간이 지나서 우연히가 아니라 GM 구동과 연동**된 것으로 볼 수 있습니다.

---

## 9. `automotive-master.cfg` 요약 (왜 이런 옵션이 있는지)

| 옵션(요지) | 한 줄 이유 |
|------------|------------|
| **gmCapable** | GM 역할 가능 표시 |
| **priority1 / priority2** | 다른 마스터와 있을 때 선출에 사용 (단독 GM이면 보조적) |
| **logSyncInterval** | Sync 주기 — 잠금 속도·부하와 트레이드오프 |
| **syncReceiptTimeout** | Sync 끊김 판단 |
| **neighborPropDelayThresh / min_neighbor_prop_delay** | P2P 지연 측정값이 비정상일 때 필터 |
| **assume_two_step** | Sync + Follow_Up 방식 (HW 타임스탬프와 잘 맞음) |
| **path_trace_enabled / follow_up_info** | 경로·정밀 정보 |
| **transportSpecific 0x1** | gPTP(automotive) 구분 |
| **ptp_dst_mac 01:80:C2:00:00:0E** | L2 PTP 표준 멀티캐스트 목적지 |
| **network_transport L2** | UDP가 아닌 **이더넷 프레임**으로 PTP |
| **delay_mechanism P2P** | Peer delay 방식 |
| **tx_timestamp_timeout** | TX HW 타임스탬프 대기 상한 |
| **BMCA noop / masterOnly** | **항상 마스터만** (선출·슬레이브 전환 최소화) |
| **inhibit_announce** | Announce 트래픽 감소 (고정 GM 전제) |
| **asCapable true** | 802.1AS capable 표시 |
| **inhibit_delay_req** | 프로파일에 맞는 delay_req 제한 |

전체 옵션 설명은 **linuxptp** 동봉 `default.cfg` 및 `man ptp4l` 을 참고합니다.

---

## 10. 트러블슈팅 체크리스트

1. **`ptp4l`가 실제로 라이다와 연결된 인터페이스**에 붙었는가? (`ip -br link`)  
2. **`automotive-master.cfg` 경로**가 맞는가? (오타 시 즉시 실패)  
3. **방화벽**이 L2 PTP를 막지 않는가?  
4. **T1 미디어 변환기**가 gPTP 통과 가능한가? (UnLock이 계속될 때 우선 의심)  
5. **도메인 번호** 웹 UI와 cfg가 일치하는가?  
6. **`ptp4l` 로그**에 에러·`MASTER` 여부가 있는가? (`-m` 로 확인)

---

## 11. 후속 작업 (권장)

- **`phc2sys`**: NIC PHC와 **시스템 시계(CLOCK_REALTIME)** 를 맞추면, ROS·bag이 시스템 시계를 쓸 때 **호스트 전체 시간축**이 일관됩니다.  
- **부팅 자동 실행**: `systemd` 유닛 등으로 `ptp4l` (및 필요 시 `phc2sys`) 상시 구동.  
- **bag 검증**: Locked 상태에서 **`/rslidar_points` `header.stamp`** 와 카메라 스탬프 관계 재측정.  
- **GPS+PPS**: 제품 SOP **2.1** 절차(하네스·설정·Section 3 검증) — gPTP와 **목적이 다를 수 있음**(시간 기준 vs 항공 플러그 배선).

---

## 12. 구성도 (참고)

```mermaid
flowchart LR
  subgraph host [호스트PC]
    ptp4l[ptp4l_GM]
    nic[NIC_enp0s31f6]
    ptp4l --> nic
  end
  subgraph link [링크]
    eth[이더넷_L2]
    nic --> eth
  end
  subgraph lidar [RoboSense_Airy]
    web[웹_PTP-GPTP]
    diag[Diagnostic_Locked]
    web --> diag
  end
  eth --> lidar
```

---

## 13. 관련 문서

- 프로젝트 코드 개요: [00.개발가이드.md](00.개발가이드.md)  
- RoboSense 공식 **Time Synchronization SOP** 및 **linuxptp** 안내 URL은 제품 매뉴얼을 따릅니다.

이 문서(`01-Airy-gPTP-locked.md`)는 **ros2-4cam 저장소**에만 있으며, **CoaxCapture** 트리는 별도 경로로 두었습니다. `00.개발가이드.md` 에서 이 파일로 링크를 달지는 **선택** 사항입니다.

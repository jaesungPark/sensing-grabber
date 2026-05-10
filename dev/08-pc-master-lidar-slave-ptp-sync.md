# 08 — PC PTP 마스터 + LiDAR 슬레이브: L3·L2 진행 과정 (소프트웨어 최소)

**목표:** Airy 웹에서 **PTP 모드**를 고른 뒤, **PC만**으로 그랜드마스터 역할을 해 LiDAR가 슬레이브로 붙게 한다.  
**전제:** LiDAR와 PC가 **같은 이더넷 L2 세그먼트**에 있다(직결 또는 스위치 한 홉). **도메인·전송층(L2/L3)·지연 방식(E2E/P2P)** 은 웹 설정과 `ptp4l`이 **한 세트로** 맞아야 한다.

**참고:** [07-capturetime-sync-check-step.md](07-capturetime-sync-check-step.md), [06-pc-ptp-master-no-sync-box.md](06-pc-ptp-master-no-sync-box.md), [05-capturetime-sync.md](05-capturetime-sync.md)  
**예제 설정:** [automotive-master.cfg](../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/automotive-master.cfg), 스크립트 [timesync_ptp_master.sh](../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/timesync_ptp_master.sh)

---

## 경로 1 — L3(UDP): PTP-E2E 또는 PTP-P2P

**Airy 웹:** Time Synchronization Source → **PTP-E2E** 또는 **PTP-P2P**. **PTP domain**을 예: `0`으로 두고 PC와 **동일한 숫자**로 맞춘다.

### 1) 패키지·NIC

- `sudo apt install linuxptp` (또는 배포판 동등 패키지).
- `ethtool -T <NIC>` 로 **hardware** 타임스탬프 가능 여부 확인. 없으면 `time_stamping software`로 먼저 시험(정밀도는 떨어질 수 있음).

### 2) 최소 `ptp4l` 설정 파일 (UDP)

파일 예: `airy-ptp-l3.conf`

**PTP-E2E** 일 때 핵심만:

```ini
[global]
domainNumber        0
priority1           128
priority2           128
clock_class         248
delay_mechanism     E2E
network_transport   UDPv4
time_stamping       hardware

[<NIC이름>]
masterOnly          1
```

**PTP-P2P** 로 웹을 맞췄다면 위에서 **`delay_mechanism`** 만 **`P2P`** 로 바꾼다. `network_transport` 는 그대로 **UDPv4**.

### 3) 실행·방화벽

- `sudo ptp4l -m -f airy-ptp-l3.conf -i <NIC이름>`
- 호스트 방화벽이 있으면 **UDP 319·320** 인/아웃 허용(멀티캐스트).

### 4) LiDAR 쪽 확인

- 웹 **Diagnostic** 등에서 시간 동기 상태 확인.
- 안 붙으면 **도메인 불일치**, **E2E/P2P 불일치**, **라우터 너머로 멀티캐스트 차단**을 우선 의심한다.

---

## 경로 2 — L2(이더넷 프레임): PTP-E2E L2 또는 PTP-GPTP

**Airy 웹:** **PTP-E2E L2** 또는 **PTP-GPTP**. 도메인은 경로 1과 같이 **0–127** 을 PC `domainNumber` 와 일치.

### 1) PTP-E2E L2 (1588, L2 + E2E)

파일 예: `airy-ptp-e2e-l2.conf`

```ini
[global]
domainNumber        0
priority1           128
priority2           128
clock_class         248
delay_mechanism     E2E
network_transport   L2
time_stamping       hardware

[<NIC이름>]
masterOnly          1
```

- **스위치**가 L2 PTP를 막지 않는지(투명 시계·패스스루) 확인.

### 2) PTP-GPTP (802.1AS에 가깝게)

- 매뉴얼상 **gPTP는 하드웨어 타임스탬프** 요구가 강하다. **i210 계열 등 PHC 지원 NIC** 권장.
- 저장소의 [automotive-master.cfg](../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/automotive-master.cfg)를 복사한 뒤 **`[global]`에 `domainNumber`** 를 Airy와 맞추고, **`[<NIC이름>]`** 섹션(또는 해당 포트)에서 **`masterOnly 1`** 등이 실제 인터페이스와 맞는지 수정한다.
- 실행 예: `sudo ptp4l -m -i <NIC이름> -P -S -2 -f automotive-master-local.cfg`  
  (`-P`·`-2` 는 배포판·설정과 **중복되지 않게** 한쪽에만 두는 것이 관리에 유리하다.)

### 3) 실행·검증

- 경로 1과 동일하게 **LiDAR 웹**에서 락/동기 표시 확인.
- 동작 여부를 나누는 것은 **`network_transport L2`** 와 **`delay_mechanism` (E2E vs P2P)** 이므로, 웹에서 고른 문자열과 conf 한 줄씩을 표로 적어 대조한다.

---

## 두 경로 비교 (한 줄)

| 항목 | 경로 1 L3 | 경로 2 L2 |
|------|-----------|-----------|
| Airy 예시 모드 | PTP-E2E, PTP-P2P | PTP-E2E L2, PTP-GPTP |
| `ptp4l` | `network_transport UDPv4` | `network_transport L2` |
| 방화벽 | UDP 319/320 중요 | 보통 이더타입 경로 |
| 하드웨어 | SW 타임스탬프도 시험 가능 | **gPTP는 HW 권장/사실상 필요** |

**정리:** 구현은 **`linuxptp` 하나 + 모드별 conf 1개 + LiDAR 웹 동일 도메인/모드`** 로 끝낼 수 있다. 세부 announce 간격 등은 장비 조합에 따라 FAE·매뉴얼 보완이 필요할 수 있다.

# PC(gPTP GM) ↔ ZU(그래버) gPTP 점검 — 개발자 가이드

**문서 위치:** 프로젝트 루트에서 한 단계 아래  
`sensing-grabber/docs/PTP-ZU-PC-gPTP-developer-guide.md`

잡다한 `dev/*`·`ros2-4cam/*` 내부에 두지 않고, **저장소 상단(깊이 1)**에만 둡니다.

---

## 1. 시스템 맥락

```mermaid
flowchart LR
  subgraph PC_Nuvo["PC (Nuvo)"]
    E31["enp0s31f6\nMAC 78:d0:04:30:7d:91"]
    PCP["ptp4l + automotive-master.cfg\ngPTP/802.1AS (domain 0)"]
    PCP --> E31
  end

  subgraph L2["동일 L2 (직접/스위치)"]
  end

  subgraph ZU["ZU (pcie_zu)"]
    E0["eth0\nMAC 9a:65:7e:f9:4f:44"]
    P4["ptp4l -i eth0 -E -S -s -m"]
    ENV["env: ptp_mode=2 (gPTP)"]
    P4 <--> E0
    ENV -.-> P4
  end

  E31 <--> L2
  L2 <--> E0
```

---

## 2. 진행 사항(요약)

| 단계 | 내용 |
|------|------|
| 1 | PC: `enp0s31f6` + `automotive-master.cfg` 로 gPTP GM 구동 (`timesync_ptp_master.sh` 등) |
| 2 | ZU: `env-set.sh ptp_mode 2` (E2E/UDP → gPTP), 재부팅 후 `ptp_mode:2` 유지 확인 |
| 3 | **PC:** `tcpdump -i enp0s31f6 … 'ether proto 0x88f7'` → **L2 gPTP 프레임 정상 관측** |
| 4 | **ZU:** `tcpdump -i eth0 … 'ether proto 0x88f7'` 및 **`ether src 78:d0:04:30:7d:91`** 필터 → **PC(GM) 출발 0x88f7 정상** |
| 5 | ZU `ptp.log`: `master offset` 등으로 **슬레이브 동기** 추가 확인(§3.4) |

**최신 현장 검증:** 위 3~4번 **양방향**에서 `0x88f7` 캡처가 **정상 표시**된 경우, **물리 링크 + Ethertype + GM 송신**까지는 **합격**으로 본다. (과거 일부 세션에서는 ZU BMCA가 로컬만 best로 남거나, PC에서 보드 `src` 0x88f7이 0건으로 보이는 **개별 이슈**가 있었음 — §7 참고.)

```mermaid
flowchart TD
  A[PC: gPTP GM enp0s31f6] --> B["tcpdump 0x88f7 OK"]
  C[ZU: ptp_mode 2] --> D[ptp4l eth0]
  B --> E{양방향 L2 PTP?}
  D --> E
  E -->|예| F[§3 절차·로그로 마무리]
  E -->|아니오| G[§6 시행착오·§7 FAE]
```

---

## 3. 검증 결과(정상 시)

```mermaid
flowchart TB
  subgraph OK["검증됨 — 최신 현장"]
    O1["PC enp0s31f6: ether proto 0x88f7 캡처 OK"]
    O2["ZU eth0: ether proto 0x88f7 캡처 OK"]
    O3["ZU: ether src PC_MAC + 0x88f7 → GM 프레임 도달"]
    O4["ZU env ptp_mode=2"]
  end

  subgraph Next["추가 권장"]
    N1["ptp.log: master offset ns 단위 안정"]
    N2["라이다/다른 망 ptp4l 과 인터페이스 혼동 없음"]
  end

  OK --> Next
```

- **0x88f7·tcpdump·`ptp.log` 한 줄 해석** → 아래 **§3.1~3.4**.

### 3.1 PC에서: GM 링크 송수신(L2 gPTP)

**PC(Nuvo)에서** 그래버와 직결(또는 동일 L2)된 인터페이스(예: `enp0s31f6`):

```bash
sudo tcpdump -i enp0s31f6 -nn -c 30 'ether proto 0x88f7'
```

| 옵션·필터 | 뜻 |
|------------|-----|
| **`-i enp0s31f6`** | PC–그래버 망에 쓰는 **랜**(환경에 맞게 변경). |
| **`-nn`** | 이름 해석 없이 MAC·숫자만. |
| **`-c 30`** | 30패킷 후 종료. |
| **`ether proto 0x88f7`** | **IEEE 802.1AS / L2 PTP** 에 쓰는 **Ethertype**. |

**기대:** Sync/Follow_Up 등 **gPTP** 계열 프레임이 **주기적으로** 보인다. (`tcpdump`가 `ethertype Unknown (0x88f7)` 로만 보여도 **값 자체는 정상**.)

### 3.2 ZU(그래버)에서: 동일 링크·PC(GM) 출발 확인

**ZU(`root@pcie_zu` 등)** 에서 PTP에 쓰는 인터페이스는 보통 **`eth0`** (PC의 `enp0s31f6` 과 **쌍** — **이름이 다름**).

```bash
tcpdump -i eth0 -nn -c 30 'ether proto 0x88f7'
```

**PC가 보낸 프레임만** 보고 싶을 때(문서 §1의 PC MAC 예시와 동일하게 맞출 것):

```bash
tcpdump -i eth0 -nn -c 30 'ether src 78:d0:04:30:7d:91 and ether proto 0x88f7'
```

| 필터 | 뜻 |
|------|-----|
| **`ether src 78:d0:04:30:7d:91`** | **GM(PC)** 의 이더넷 SA. 현장 MAC은 `ip link` / `ethtool` 로 확인. |
| **`ether proto 0x88f7`** | L2 gPTP만. |

**기대:** 위 두 명령 모두 **0이 아닌 패킷 수** — **PC→그래버** 로 `0x88f7` 이 **도달**하고 있음을 의미한다.

> ZU에 `sudo`·`timeout` 이 없을 수 있음 → **root**에서 실행하거나 **`-c N`** 만으로 종료.

### 3.3 `0x88f7` 의미(고정)

- **Ethertype `0x88f7`** = **이더넷에 직접 실리는** PTP(802.1AS / gPTP 계열 캡처에 **일반적으로 동일 필터** 사용).
- **UDP 319/320** 를 쓰는 **L4 PTP** 와는 **다른 축** — ZU는 **`ptp_mode 2`(gPTP)** 일 때 **0x88f7** 로 맞춰 점검한다(§6.1).

### 3.4 ZU `ptp.log`: `master offset` 등

**실시간:**

```bash
tail -f /data/bsplog/ptp.log
```

예시 한 줄:

```text
ptp4l[824.078]: master offset       2686 s3 freq  -16848 path delay     25638
```

| 토막 | 설명 |
|------|------|
| **`master offset`** | **슬레이브(ZU) 시계 − Grandmaster(PC) 시계** 에 가까운 오차. 단위는 **보통 ns**(수치가 `±1e6`이 아니라 **수천**이면 **µs 미만**). |
| **`path delay`** | 링크 지연 추정(동일 맥락에서 **ns**). |
| **`s3` 등** | `ptp4l` 상태 코드(버전별 표기; **Locked에 가까운 안정 구간**이면 OK로 보면 됨). |

**`selected local clock … as best master` 가 자기 MAC만 반복**되는 경우는 §7의 **과거 GAP** 와 같이, **BMCA/설정**을 FAE와 재확인한다. **tcpdump가 정상이어도** 로그만으로는 **슬레이브 수렴 완료**를 단정하지 말고 **offset 안정**을 함께 본다.

---

## 4. FAE/벤더·다음 단계

**정상:** §3.1~3.2에서 **양방향 `0x88f7`** 이 보이면, **링크·Ethertype·GM 도달**은 통과한 것으로 문서화해도 된다.

**이상 시** 아래를 묶어 전달한다.

```mermaid
flowchart LR
  subgraph T1["재현 팩"]
    a1["ZU: ptp.log, ptp4l 프로세스 한 줄"]
    a2["PC·ZU: tcpdump 각각 -c 30 0x88f7"]
  end

  subgraph T2["FAE 질의"]
    b1["ptp_mode 2·gPTP P2P·도메인 일치"]
    b2["BMCA 로컬만 best / offset 발산"]
  end

  T1 --> T2
```

---

## 5. PC→그래버 PTP(0x88f7) vs “반대 방향”(오해 풀기)

- **이더넷 링크**는 **양방향**이다.
- **PC 쪽** `tcpdump -i enp0s31f6 'ether proto 0x88f7'`: 링크 위의 **모든** L2 PTP(자신이 보낸 것·상대가 보낸 것이 **같은 버스**에 섞여 보일 수 있음).
- **ZU 쪽** `ether src <PC_MAC> and ether proto 0x88f7`: **PC(GM)에서 나온** gPTP만 골라 **수신 경로**를 확인.
- **역방향(보드→PC)** 을 PC에서만 확인하려면 예:  
  `sudo tcpdump -i enp0s31f6 -nn -c 30 'ether src 9a:65:7e:f9:4f:44 and ether proto 0x88f7'`  
  (보드 MAC은 현장 `ip link` 기준으로 교체.) **PdelayResp** 등은 **짧은 샘플**에서만 보일 수 있다.

---

## 6. 설정·확인 시 시행착오(현장)

### 6.1 축이 다른 경우(가장 흔한 착오)

| 착오 | 올바른 이해 |
|------|-------------|
| ZU **`ptp_mode: 0` (E2E)** + **`ptp_net: 0` (UDP)** | PC gPTP는 **L2(0x88f7)**. 축이 다르면 “같은 PTP”로 **안 잡힘** → `env-set.sh ptp_mode 2` 후 `env-get`으로 **2** 확인. |
| **라이다(1번 망)** `enp8s0` **ptp4l** 과 **그래버(2번 망)** `enp0s31f6` **혼동** | 케이블·프로세스가 **다른 망**. 그래버 점검은 **항상 `enp0s31f6`(PC) ↔ `eth0`(ZU)** 쌍. |

### 6.2 명령·환경 착오

| 증상 | 원인 | 조치 |
|------|------|------|
| `env-set.sh node ptp_mode 2` 실패(Usage만) | `node` 는 **지원 인자가 아님** | `env-set.sh ptp_mode 2` (태그·값 **둘만**). |
| `tcpdump` syntax error / 0 packets | **잘못된 IF·MAC** | **PC = `enp0s31f6`**, **ZU = `eth0`**, MAC은 **실제** 값. |
| ZU: `timeout: not found` | **BusyBox** 등 | `tcpdump -c N` 만 사용. |
| ZU: `sudo: not found` | root | **root**에서 `tcpdump` 직접 실행. |
| ZU에 `enp0s31f6`로 캡처 | **PC 인터페이스 이름** | ZU는 **`-i eth0`**. |

### 6.3 확인 절차(권장 순서) — **최신**

1. **PC:** `ps` 로 `ptp4l` … **`-i enp0s31f6`**, **`automotive-master.cfg`**(또는 동일 역할 설정) 확인.  
2. **PC:** `sudo tcpdump -i enp0s31f6 -nn -c 30 'ether proto 0x88f7'` → 패킷 **정상**.  
3. **ZU:** `env-get.sh all` → **`ptp_mode`: 2** 등.  
4. **ZU:** `tcpdump -i eth0 -nn -c 30 'ether proto 0x88f7'` → 패킷 **정상**.  
5. **ZU:** `tcpdump -i eth0 -nn -c 30 'ether src <PC_MAC> and ether proto 0x88f7'` → **GM 출발** 프레임 **정상**(현장: `78:d0:04:30:7d:91`).  
6. **ZU:** `tail -f /data/bsplog/ptp.log` → **`master offset`·`path delay`** 안정 구간인지 확인(§3.4).  
7. **(선택) PC:** `ether src <ZU_MAC> and ether proto 0x88f7` → **보드 측 L2 PTP** 역방향 확인.

### 6.4 Mermaid(노트)

- 노드 라벨에 **큰따옴표 `"` 를 직접 넣지** 말고 **`["한 덩어리"]`** 형식 사용(일부 뷰어 파싱 오류 방지).

---

## 7. 과거 관측(GAP) — 세션별로 다를 수 있음

아래는 **특정 세션**에서만 나온 현상으로, **최신 현장에서는 §2~3처럼 양방향 캡처가 정상**인 경우가 있다.

| 현상 | 해석(당시) |
|------|------------|
| ZU `ptp.log`: `selected local clock 9a657e.fffe.f94f44 as best master` 반복 | BMCA 상 **로컬이 best**로 남은 상태로 읽을 수 있음 — **tcpdump 정상과 병행**해 offset·FAE 확인. |
| PC: `ether src 9a:65:7e:f9:4f:44 and ether proto 0x88f7` → **0 packets** | **짧은 창** 또는 **P2P 구간**에서만 보드 SA가 보이지 않을 수 있음 — **§6.3 7번** 선택 캡처로 재시도. |

---

*최초: Nuvo gPTP↔ZU(pcie_zu) 캡처·env 기반. **2026-04 업데이트:** PC·ZU **양방향 `tcpdump` 0x88f7 정상** 절차·`master offset` 설명 반영. §7: 과거 GAP 보존.*

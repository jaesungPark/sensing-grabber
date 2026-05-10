# u-blox: LiDAR로 나가는 UART에서 UBX 끄고 NMEA만 내보내기 (u-center)

LiDAR GPS 입력 핀으로 **같은 UART TX**를 쓸 때, 스트림에 **UBX(`b5 62 …`)가 섞이면** 일부 파서는 NMEA 동기가 깨져 **GPRMC 없음**으로 보일 수 있습니다.  
해결은 **그 물리 포트(LiDAR에 연결된 UART)** 에 대해 **송신 프로토콜을 NMEA만** 두는 것입니다.

## 원칙 (중요)

| 포트 | 권장 출력 | 이유 |
|------|-----------|------|
| **USB** (PC ↔ u-center) | **UBX + NMEA** 유지 | u-center가 설정 읽기/쓰기·로그에 UBX를 씀. USB만 UBX 끄면 조작이 불편해질 수 있음. |
| **UART1 / UART2** (라이다 **GPS RX** 배선) | **NMEA만** | 라이다는 보통 ASCII NMEA만 기대. |

즉, **“라이다에 실제로 연결된 UART”만** `Out`에서 UBX를 끕니다. USB는 그대로 두어도 됩니다.

## u-center Configuration View — 화면 그대로 따라하기

아래는 창 제목이 **`Configure - Ports`** 이고, 본문 상단이 **`UBX - CFG (Config) - PRT (Ports)`** 인 경우(u-center 2 계열) 기준입니다.

### 1) 포트와 출력 프로토콜 바꾸기

1. **Configuration View** 를 연다 (메뉴에서 **Receiver configuration** / **Configuration View** 등).
2. 왼쪽 목록에서 **`PRT (Ports)`** 를 선택한다.
3. **`Target`** 드롭다운에서 **라이다 GPS RX에 연결된 UART**를 고른다.  
   - 예: **`1 - UART1`** (모듈 `TX1` → 라이다 `GPRMC`/GPS RX 배선이 여기로 나가는 경우가 많음.)
4. **`Protocol out`** 드롭다운을 연다.  
   - 현재 예시처럼 **`0+1+5 - UBX+NMEA+RTCM3`** 이면 UBX·RTCM 바이트가 섞여 나간다.
   - 라이다로 **ASCII NMEA만** 보내려면 **`1 - NMEA`** 를 선택한다.  
     (목록에 **`1 - NMEA`** 가 보이면 그것만 선택하면 된다.)
5. **`Protocol in`** 은 PC에서 해당 UART로 보정 데이터를 넣지 않는다면 그대로 두어도 되고, 필요 시 문서에 맞게 조정한다. **라이다 쪽 “깨짐” 방지의 핵심은 `Protocol out` 이다.**
6. **`Baudrate`**, **`Databits`**, **`Stopbits`**, **`Parity`** 를 라이다 웹 **GPS Baud**(예: 9600, 8N1)와 **일치**시킨다.

### 2) 리시버 RAM에 즉시 반영 (Send)

1. 같은 **`PRT (Ports)`** 패널 하단 도구줄에서 **`Send`** 버튼을 누른다.  
   - 아이콘은 문서에 화살표가 칩(리시버) 쪽으로 들어가는 형태로 표시되는 경우가 많다.  
   - 이 동작은 변경 내용을 **RAM에 적용**한다. 이 시점부터 해당 UART 송신은 **설정한 대로** 나가야 한다.

### 3) 전원 재시작 후에도 유지하려면 (Flash/비휘발 저장)

RAM만 바꾸면 전원을 끄면 초기화될 수 있으므로, **현재 구성을 플래시에 저장**한다.

1. 왼쪽 목록에서 **`PRT`** 가 아니라 **`CFG (Configuration)`** 또는 이름에 **Configuration / 저장** 이 포함된 **`CFG`** 항목으로 스크롤해 연다.  
   (제품·펌웨어에 따라 **`CFG - CFG`** 처럼 중복 이름이 있을 수 있다 — **“현재 설정을 리시버에 저장(Save current configuration)”** 문구가 있는 쪽을 연다.)
2. **`Save current receiver configuration`** / **`Save current configuration`** 등 **저장** 옵션을 선택한다.
3. 리시버마다 **`Storage`(저장 대상)** 를 고르는 항목이 있다:  
   - **`Flash`** (또는 **Battery backed RAM + Flash**) 를 선택해 **비휘발**로 남기는 것이 일반적이다.  
   - **`Set in Flash`** / **`Send to Flash`** 형태의 버튼이면 동일 목적이다.
4. 그 화면에서 **`Send`** 를 눌러 UBX 명령으로 리시버에 기록한다.

저장 항목 이름이 조금 다를 수 있으나, 목표는 **“현재 RAM 설정을 플래시에 백업”** 한 번 수행하는 것이다.

### 4) 적용 확인 (선택)

- **`PRT`** 로 다시 돌아가 **`Poll`**(안테나/폴링 아이콘)이 있으면 눌러, 리시버에서 다시 읽어 **`Protocol out` 이 `1 - NMEA`** 로 읽히는지 확인한다.

---

## u-center에서 설정 (한 줄 요약)

1. **`PRT (Ports)`** → **`Target`** = 라이다 UART → **`Protocol out`** = **`1 - NMEA`** → 보드레이트 일치 → **`Send`**.
2. **`CFG`** → **현재 설정 Flash 저장** → **`Send`**.
3. 메뉴 이름은 **u-center 2.x / 리시버 종류**에 따라 조금 다를 수 있다.

### Messages / 메시지 비율 (선택)

같은 u-center의 **Messages**(또는 **CFG-MSG**, **Enable MSG**)에서 **해당 UART로 나가는 문장**을 줄이면 더 안정적일 수 있습니다. 최소로는 **RMC**(및 필요 시 **GGA** 등 매뉴얼에 명시된 것만)만 해당 포트에 켜 두고, 나머지 NMEA는 끕니다.  
(문장이 너무 많으면 9600에서 버퍼·지터 이슈가 날 수 있습니다.)

## 적용 확인 (Ubuntu IPC)

저장소 스크립트로 동일 포트를 다시 보면 됩니다.

```bash
cd ~/works/sensing-grabber
./dev/tsync-lab/scripts/check_gnss_serial_ipc.sh /dev/ttyACM0 9600
```

- **첫 256바이트 `xxd`**: `b5 62`가 **줄고**, **`24`(`$`)로 시작하는 텍스트** 비중이 **커지면** NMEA 위주로 바뀐 것입니다.
- **`RMC` 줄**이 깨끗한 한 줄로 보이면(바이너리와 덜 섞이면) 라이다 쪽 파서에도 유리합니다.

**주의:** PC가 **USB CDC(`/dev/ttyACM0`)** 로만 붙어 있다면, 위 출력은 **USB 포트** 기준입니다. 라이다는 **모듈의 UART1 TX**에 따로 연결했다면, **UART1만 NMEA-only로 설정**했는지 확인해야 하고, USB 쪽 스트림은 여전히 UBX가 섞일 수 있습니다.

## UBX CFG 참고 (고급)

프로토콜 마스크 개념은 **`CFG-PRT`** 의 **outProtoMask**(송신)입니다. 해당 UART에서 **UBX 비트를 끄고 NMEA 비트만 켠 값**으로 맞추면 동일 효과입니다. 정확한 비트 정의는 사용 중인 칩 **Interface Description** PDF를 따릅니다.

## 관련 문서

- [`lidar-bag-gps-sync-validation-step3.md`](lidar-bag-gps-sync-validation-step3.md) — bag 검증·IPC 시리얼 부록
- [`work-log-lidar-gps-timesync-2026-05.md`](work-log-lidar-gps-timesync-2026-05.md) — 작업 로그

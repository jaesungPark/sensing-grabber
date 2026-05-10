# 체크리스트 1→5 — 특히 3단계: ROS2 bag + Python

웹에서 **GPRMC Absent / Time sync UnLock**일 때, **절대시각(GNSS lock) 신뢰는 웹·FAE 쪽**에서 판단하고, **bag에서는 “시간축이 어떻게 움직이는지”**만 검증합니다.

## 사전: 1·2 (몇 분)

1. **웹 Diagnostic** 스크린샷 저장 (`PPS`, `GPRMC`, `Time sync` 등).
2. bag 폴더에 `README.txt` 등으로 한 줄 전제 적기 (예: `GPRMC Absent, UnLock — 절대시각 미검증`).

## 3단계: bag 녹화 (15~30분)

터미널 예 (토픽명은 환경에 맞게):

```bash
source /opt/ros/humble/setup.bash
cd ~/bags
ros2 bag record -o session_gps_check /rslidar_points
# … 수십 초~수분 후 Ctrl+C
```

카메라가 있으면 나중에 4단계용으로 같이 녹화:

```bash
ros2 bag record -o session_gps_check /rslidar_points /camera0/image_raw
```

## 3단계: Python 분석 (동일 bag 디렉터리)

스크립트는 **`robosense_ws` 안이 아니라** 저장소 **`sensing-grabber` 루트** 아래에 있습니다:  
`dev/tsync-lab/scripts/ros2_bag_pointcloud_stamp_vs_bagtime.py`

**저장소 루트** (`~/works/sensing-grabber`)에서 — 경로는 **`dev/...`** 입니다 (`../dev` 아님):

```bash
cd ~/works/sensing-grabber
source /opt/ros/humble/setup.bash
python3 dev/tsync-lab/scripts/ros2_bag_pointcloud_stamp_vs_bagtime.py \
  --bag ~/bags/session_01 \
  --topic /rslidar_points \
  --storage sqlite3
```

**어디서든 (경로 헷갈릴 때):** 루트의 래퍼 사용:

```bash
cd ~/works/sensing-grabber
source /opt/ros/humble/setup.bash
./run_ros2_bag_stamp_vs_bagtime.sh --bag ~/bags/session_01 --topic /rslidar_points --storage sqlite3
```

**`robosense_ws`에만 있을 때**는 한 단계 올라가서:

```bash
cd ~/works/sensing-grabber/robosense_ws
source /opt/ros/humble/setup.bash
python3 ../dev/tsync-lab/scripts/ros2_bag_pointcloud_stamp_vs_bagtime.py \
  --bag ~/bags/session_01 \
  --topic /rslidar_points \
  --storage sqlite3
```

또는 `~/works/sensing-grabber/run_ros2_bag_stamp_vs_bagtime.sh` 를 **절대 경로**로 호출해도 됩니다.

MCAP bag이면 `--storage mcap`.

**`Bag path must be...` / `path does not exist` 가 나오면:**  
`--bag`에는 **`.db3` 파일이 아니라**, 그 안에 `metadata.yaml`과 `*.db3`(또는 `*.mcap`)가 들어 있는 **폴더**를 넘깁니다.  
먼저 `ls ~/bags` 로 실제 폴더 이름을 확인하세요 (`session_gps_check` 가 없으면 다른 이름일 수 있음).

### 스크립트가 하는 일

- 연속 프레임의 **`header.stamp` 간격(ms)** 통계 (평균·표준편차 등).
- bag에 기록된 **메시지 시각 간격**과 비교 가능하면 **`|Δheader - Δbag|`** 로 기록 지터를 대략 봅니다.
- **`header.stamp.sec`가 1e9 미만**이면, RoboSense `rslidar_sdk`에서 흔한 **“MSOP UTC 일부를 sec에 넣은 값”**으로 간주하고, **“(bag - header) = UTC 오프셋”으로 읽지 말 것**이라고 안내합니다.

### 기록할 것 (실험 노트)

- 위 명령 **전체 출력** 붙여넣기.
- 한 줄 해석: 예) `header delta mean ~100ms @10Hz`, `non-Unix header → 절대시각은 bag만으로 검증 불가`.

## 4단계 (선택): 카메라와의 상대 시각

이미 있는 스크립트로 nearest / prev 라이다 정렬 통계를 냅니다.

```bash
cd ~/works/sensing-grabber
source /opt/ros/humble/setup.bash
python3 dev/tsync-lab/scripts/bag_header_stamp_sync.py \
  --bag ~/bags/session_01 \
  --camera /camera0/image_raw \
  --lidar /rslidar_points \
  --mode both
```

## 5단계: 데이터 티어

| 티어 | 조건 | 용도 |
|------|------|------|
| T0 | 웹 Lock + GPRMC OK | 융합·보고 본값 |
| T1 | UnLock / GPRMC Absent | 실험·드라이버; 절대시각 주장 금지 |

---

## 부록: IPC에서 GNSS 시리얼 수신 확인 (GPRMC 전 단계)

LiDAR 웹이 **GPRMC Absent**일 때, **Ubuntu IPC에서 u-blox USB가 실제로 바이트를 내보내는지** 먼저 확인합니다.  
`timeout … cat … | wc -c`의 **`Terminated`는 timeout 종료로 흔히 보이며**, **`wc -c` 숫자가 중요**합니다.

저장소 스크립트 (sudo로 포트 점유 프로세스 표시 포함):

```bash
cd ~/works/sensing-grabber
./dev/tsync-lab/scripts/check_gnss_serial_ipc.sh /dev/ttyACM0 9600
```

- **`bytes_5s=0`**: 보드레이트·`/dev` 불일치, 배선, 또는 `gpsd`/CuteCom 등이 포트 점유.
- **`bytes_5s>0`**: 아래 hex에서 `$`(0x24) 시작 줄이 보이면 NMEA 혼합; 바이너리만이면 UBX 위주 출력일 수 있음.
- LiDAR가 **GPRMC Absent**인데 PC에서는 RMC가 보이면, **라이다로 나가는 UART에서 UBX 출력 끄기**를 검토: [`ublox-uart-nmea-only-ucenter.md`](ublox-uart-nmea-only-ucenter.md).

### 부록: GPRMC/RMC 주기 로그 (rslidar_sdk 아님)

**포인트클라우드 드라이버는 GNSS NMEA를 받지 않습니다.** 웹의 GPRMC 상태와 별개로, **PC가 물고 있는 GNSS USB 시리얼**(예: `/dev/ttyACM0`)에서만 RMC를 세어볼 수 있습니다.

```bash
cd ~/works/sensing-grabber
./run_nmea_rmc_monitor.sh --device /dev/ttyACM0 --baud 38400
# 또는: python3 dev/tsync-lab/scripts/nmea_rmc_monitor.py -d /dev/ttyACM0 -b 9600
```

- **`approx_hz`가 ~1** 에 가깝고 RMC 줄이 찍히면, PC 기준으로는 NMEA RMC가 들어오는 것입니다.  
- **라이다 웹과 불일치**하면, 원인은 **라이다 전용 UART 배선·토커 ID·펌웨어** 쪽으로 좁혀집니다.

관련 문서: [`ublox-uart-nmea-only-ucenter.md`](ublox-uart-nmea-only-ucenter.md), `docs/camera-lidar-timestamp-sequence.md`, `dev/tsync-lab/scripts/` 내 다른 bag 스크립트.

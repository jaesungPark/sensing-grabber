# 하위단(드라이버·장치) 타임스탬프 확인 가이드

애플리케이션(ROS) 이전·이후의 **지터**를 줄이려면, 먼저 **V4L2/그래버**와 **라이다**가 **하위 단**에서 어떤 시각을 주는지 확인하는 것이 좋습니다.  
카메라–라이다 **공통 PTP** 절차는 [20-lidar-user-guide.md](20-lidar-user-guide.md)를 참고합니다.

---

## 0. 센서 퓨전: 1대 → 2대 → 4대로 나누는 것에 대해 (권장)

> **1채널만 먼저 ROS로 확인하는 절차**는 [22_single_camera_verification_guide.md](22_single_camera_verification_guide.md)에 정리했습니다.

**한 대만으로 먼저 맞추고 확장하는 접근을 권장합니다.**

- **1대(카메라) + 라이다**에서 **시간축(PTP Lock)**, **토픽/백 타임스탬프**, **최근접 정렬 오프셋**이 안정적인지 먼저 잡으면, 문제가 **“융합 로직”**인지 **“멀티캠 동기/대역”**인지 나누기 쉽습니다.
- **2대**로 올릴 때는 **같은 그래버/트리거** 하에서 **채널 간 skew**(지연 차)만 추가로 보면 됩니다.
- **4대**는 CPU·PCIe·메모리 대역, ROS 노드 부하가 겹쳐 **지터가 커질 수** 있으므로, **하위단·PTP**가 1·2대에서 이미 검증된 뒤 진행하는 편이 **원인 추적 비용**이 적습니다.

즉, **“시계·타임스탬프 의미”를 1+LiDAR에서 고정**한 뒤 **다채널·부하**를 쌓는 순서가 일반적으로 안전합니다.

---

## 1. V4L2: `v4l2-ctl`로 버퍼 타임스탬프 보기 (ROS/ OpenCV 이전)

드라이버가 넘기는 **캡처 시점**에 가장 가깝게 보이는 값은, OpenCV `read()`가 아니라 **V4L2 스트리밍**으로 얻는 **`cap dqbuf` 로그**입니다.

### 1.1 단일 장치·소량 프레임 (권장)

```bash
# 포맷이 필요하면 먼저 (예: 문서/매뉴얼 기준)
# v4l2-ctl -d /dev/video0 --set-fmt-video=width=1920,height=1536,pixelformat=UYVY

v4l2-ctl --stream-mmap --stream-count=5 -d /dev/video0 --verbose
```

**볼 것:**

- `VIDIOC_STREAMON` 이후 `cap dqbuf` 줄
- `ts: … (ts-monotonic, ts-src-eof)` — **monotonic** 이면 부팅 이후 흐르는 시계( wall-clock TAI/UTC와는 다를 수 있음)
- `delta: 50.000 ms` 등 — **프레임 간격**이 기대(트리거/설정 Hz)와 맞는지

`cap dqbuf`가 **아예 안 나오면** RAM 부족이라기보다 **트리거/초기화/점유 충돌** 쪽을 먼저 봅니다. ([19_v4l2_ros_exclusive_checklist.md](19_v4l2_ros_exclusive_checklist.md))

### 1.2 0~3채널 빠른 비교 (배치 스크립트)

리포에 포함된 스크립트로 **채널별** 마지막 몇 줄을 볼 수 있습니다.

```bash
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash
./check_hw_timestamps.sh
```

(내부는 각 `/dev/video0`~`video3`에 대해 `v4l2-ctl --stream-mmap --stream-count=3`를 돌리고 `tail`로 일부를 출력합니다.)

**해석:** 여러 채널의 **ts·delta**가 **같은 기준(모노토닉)** 위에서 **일관되게 증가**하는지, 채널 간 **눈에 띄는 시프트**가 없는지 보면, **하드/트리거/드라이버** 측 멀티채널 정렬 힌트가 됩니다.

### 1.3 포맷·역할 확인 (참고)

```bash
v4l2-ctl -d /dev/video0 --get-fmt-video
v4l2-ctl -d /dev/video0 --all
```

---

## 2. ROS `multi_camera` 쪽 `header.stamp`와의 관계 (한계)

- 파라미터 `use_hardware_timestamp: true`일 때는 **`cap.read()`(또는 GStreamer 콜백) 직후**의 **ROS 시각**을 `Image.header.stamp`에 넣는 경로입니다.
- 코드상 **V4L2 `buf.timestamp`는 OpenCV 경로로는 노출되지 않는다**는 주석이 있어, **ROS 토픽 시각 = 캡처 하드웨어 EOF 시각**이라고 **단정할 수는 없습니다**.
- 따라서 **“하위단이 맞는지”**는 **1절 `v4l2-ctl`**, **“앱이 어느 정도 지터인지”**는 **같은 시계( PTP+`phc2sys` 등)** 를 맞춘 뒤 `header.stamp`·라이다 토픽을 비교하는 식으로 **역할을 분리**하는 것이 좋습니다.

---

## 3. PTP/랜: NIC 타임스탬프 (Linuxptp)

PTP는 **“같은 절대시간 축”**에 카메라·PC·라이다를 올리는 데 쓰입니다.

```bash
sudo ethtool -T <인터페이스이름>
```

- `Capabilities`에 **hardware/software** + **TX/RX** 가 보이는지 (자세한 설명은 [20-lidar-user-guide.md](20-lidar-user-guide.md) 4절).

`ptp4l` / `phc2sys` 로 **시스템 시계**를 PTP에 맞추면, ROS `now()`·`header.stamp`·라이다 SDK 시각의 **해석**이 쉬워집니다. (구체 명령은 사용 중인 `timesync_ptp_master.sh`·[automotive-master.cfg](../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/automotive-master.cfg) 등 **실제 쓰는 쪽**의 주석/스크립트를 따릅니다.)

---

## 4. 라이다: 애플 토픽 이전/병행

- **RSView** 하단 바의 **라이다 타임스탬프**가 **클럭 소스**와 맞는지.
- **웹 Diagnostic** — PTP/GPS **Locked** 여부 ([20](20-lidar-user-guide.md)).
- **DIFOP UDP** — Wireshark로 **동기 모드·상태** 바이트(매뉴얼 절) 확인.

`rslidar_sdk`의 **`use_lidar_clock: true`** 후 토픽 시각이 **센서 시계**에 가깝게 쓰일 수 있으나, **PC 시계와의 관계**는 PTP로 맞춥니다.

---

## 5. dmesg / 드라이버 (이상 시만)

```bash
sudo dmesg -T | tail -80
```

스트리밍/트리거 오류가 찍히는지 **참고**용으로 봅니다. 일상적 타임스탬프 “측정”의 1선은 아닙니다.

---

## 6. 짧은 체크리스트

- [ ] PTP(또는 GPS) **Locked** (라이다 웹 + `ethtool` + 마스터 프로세스)
- [ ] `v4l2-ctl --verbose`로 **각 `/dev/video*`** `cap dqbuf` **ts·delta** 확인
- [ ] `check_hw_timestamps.sh`로 **0~3** 한 번에 스냅샷
- [ ] ROS는 **`use_hardware_timestamp` 의미**를 알고, **V4L2 buf.ts와 동일하다고 가정하지 않기**
- [ ] 1+LiDAR **오프셋**이 안정일 때만 **2·4채널**로 확장

---

## 관련 문서

- [23_timestamp_header_sync_and_1ms.md](23_timestamp_header_sync_and_1ms.md) — 누가 `header`를 쓰는지, bag·스크립트 비교, 1ms 관점(mermaid)
- [20-lidar-user-guide.md](20-lidar-user-guide.md) — PTP/웹/RSView
- [19_v4l2_ros_exclusive_checklist.md](19_v4l2_ros_exclusive_checklist.md) — v4l2-ctl과 `multi_camera` 동시 사용 금지
- [ros2-4cam/doc/14_현재까지의문제.md](../ros2-4cam/doc/14_현재까지의문제.md) — CCG3·V4L2·OpenCV 배경

# STEP 4–5 — 데이터 검증·부팅 후 자동화 (운영 가이드)

## PTP 잠김(Locked) · `phc2sys` · NTP — 운영 확정 (Step 1)

**목표:** 센서·백에 실릴 `header.stamp`의 **절대축**이 비교 가능한 상태(라이다 웹 **Locked**, PC에서 **`phc2sys`가 `CLOCK_REALTIME`을 NIC PHC에 맞출 때 NTP와 경쟁하지 않음**).

| 항목 | 통과 기준(요지) | 자세한 절차 |
|------|-----------------|------------|
| **PTP 잠김** | 라이다(Airy) **웹/진단**에서 **Locked**; Lock 직전·직후 **한 번 스텝**은 정상에 가깝고, **수 초마다 반복 점프**는 이상 신호 | 아래 **§4.1** |
| **`phc2sys` vs NTP** | PTP 실험·bag 비교 구간에서는 **`chrony` / `systemd-timesyncd` 비활성** — 둘이 동시에 시스템 시계를 만지면 `phc offset`이 **ms~수십 ms**로 튀고 UnLock이 날 수 있음 | [01-진행중 — 「PTP 실험 중 NTP 비활성화」](../01-진행중개선및확인사항.md) |
| **확인** | `journalctl -u tsync-lidar-ptp4l.service -u tsync-lidar-phc2sys.service -b -f` — `phc offset`이 대략 **ns~백 ns**대에서만 오가고 **수 ms 한 방**이 없으면 NTP와 싸우지 않는 상태로 봄 | 동일 절 **로그로 보는 정상** |
| **그래버(2번 망) + PC `ptp4l`** | **이 저장소 기본: B안** — [`timesync_ptp_master.sh`](../../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/timesync_ptp_master.sh)에서 **`killall ptp4l` 비활성**(라이다 망 `ptp4l`과 **공존**). **A안**(그래버 스크립트 실행 **후** `run-ptp4l.sh`로 라이다 GM **재기동**)은 **B 미적용·구버전 스크립트** 쓸 때 | 아래 **§5.1** |

**`timedatectl`:** NTP/synchronized 가 기대와 맞는지 잠깐 본다(PTP만 쓰는 구간이면 NTP off가 정상).

---

## STEP 4 — 데이터로 검증

### 4.1 라이다 포인트클라우드 / MSOP 타임스탬프

**목표:** Diagnostic **Locked 전후**로 포인트에 붙는 시간이 **갑자기 점프·NaN·1970** 없이 이어지는지 확인한다.

**방법 예시 (ROS2 사용 시):**

- 짧게 녹화: `ros2 bag record /your/pointcloud_topic` (수십 초면 충분).  
- 재생하며 첫 포인트 또는 메시지 헤더 `stamp` 를 눈으로/스크립트로 스캔한다.  
- **Locked 직전·직후** 구간을 나눠서 보면, 잠금 시 **시각 축이 한 번 스텝**할 수 있음(정상에 가까운 현상). **주기적으로 수 초씩 튀면** 이상 신호.

**ROS 없이:** RSView·제조사 툴에서 **시간 표시**가 연속적인지, 또는 PCAP/바이너리 덤프를 짧게 떠서 타임 필드만 추출한다.

### 4.2 (선택) PC에서 패킷만 재확인

```bash
sudo tcpdump -i enp8s0 -nn 'udp port 319 or udp port 320' -c 10
```

Locked 상태에서 **domain 0** 패킷이 계속 나가면 된다.

### 4.3 카메라 (v4l2)

`ts` 가 **0이 아닌 값**으로 나오기 시작했으면 1차 목표는 달성한 것에 가깝다. **절대시각(UTC)·PTP와 일치**까지 필요하면 **드라이버·캡처 파이프라인**을 별 이슈로 남긴다.

### 4.4 ROS2 — 라이다 토픽·녹화·재생 (노트용 요약)

**전제:** `rslidar_sdk` 노드가 떠 있어야 `/rslidar_points` 가 생긴다. 토픽명은 [config.yaml](../../robosense_ws/src/rslidar_sdk/config/config.yaml) 의 `ros_send_point_cloud_topic` 과 같다(기본 `/rslidar_points`).

**매번 할 일 — 터미널마다 한 줄씩**

```bash
source ~/works/sensing-grabber/robosense_ws/install/setup.bash
```

**1) 토픽 있는지**

```bash
ros2 topic list | grep rslidar
```

**2) 주기(Hz) — bag 재생 중이거나 라이다 구동 중**

```bash
ros2 topic hz /rslidar_points
```

- `average rate` 가 **설정에 가까우면**(예: ~10 또는 ~20) **끊김 없이 publish** 중.  
- `min`/`max` 가 들쭉날쭉하면 **부하·QoS·네트워크** 점검.

**3) 짧게 녹화**

```bash
cd ~/bags
ros2 bag record /rslidar_points -o my_session01
# Ctrl+C 로 종료
ros2 bag info my_session01
```

- `Messages: 0` 이면 **노드 미기동·토픽명 오타·다른 ROS_DOMAIN_ID** 등.

**4) 재생 + 스탬프 눈으로 보기**

터미널 A:

```bash
cd ~/bags
ros2 bag play my_session01
```

터미널 B (둘 다 `source install/setup.bash`):

```bash
ros2 topic echo /rslidar_points
```

YAML 안 **`header:` → `stamp:`** 의 `sec` / `nanosec` 가 **대체로 앞으로만 가는지**, 프레임 간격이 **너무 튀지 않는지** 본다. 느리게 보려면 A에서 `ros2 bag play my_session01 --rate 0.5` .

**5) 실행 파일 이름이 헷갈릴 때**

```bash
ros2 pkg executables rslidar_sdk
```

---

## STEP 5 — 정리·자동화

### 5.1 `timesync_ptp_master.sh` 와의 순서 (중요) — **저장소 기본: B안**

구버전·미패치 `timesync_ptp_master.sh` 는 내부에서 **`killall ptp4l`** 을 호출해, **같은 PC**에서 돌고 있는 **라이다 망용 `ptp4l`까지 전부 종료**할 수 있다. **부팅·스크립트 순서**는 다음 중 **하나**로 통일한다.

- **A안(대안):** `timesync_ptp_master.sh enx…` 실행 **후**, 반드시 **`run-ptp4l.sh`** 를 다시 실행한다(라이다 GM·ptp4l 복구). **원본 CoaxCapture 스크립트를 그대로 쓸 때**  
- **B안(이 저장소 기본):** [`pcie_zu_tools/timesync_ptp_master.sh`](../../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/timesync_ptp_master.sh) 에서 **`killall ptp4l` 를 호출하지 않는다**(현재 그렇게 반영됨). **같은 `ptp4l` 인스턴스가 동일 NIC에 이중으로 떠 있지 않은지**는 그래버 망 전용으로 스크립트를 돌릴 때만 점검.

systemd 에 넣을 때: **A안**을 쓰면 **그래버용 → 라이다 `ptp4l` 재기동** 순서로 `After=` / 래퍼 셸을 맞춘다. **B안**이면 **라이다 `ptp4l`·`phc2sys`** 를 그래버 스크립트가 **끄지 않으므로** 순서 충돌이 **A보다 덜하다** — 그래도 **2번 망**에서 `timesync`를 부팅 시에만 돌린다면 `run-ptp4l`보다 **나중**에 두는 편이 안전한 경우가 많다(현장 `Before=`/수동 확인).

### 5.2 systemd 예시 (개념)

`/etc/systemd/system/tsync-lidar-ptp4l.service` (내용은 환경에 맞게 경로 수정):

```ini
[Unit]
Description=PTP master for LiDAR (tsync-lab TSYNC-2026-04)
After=network-online.target
Wants=network-online.target

[Service]
Type=simple
ExecStart=/home/nx/works/sensing-grabber/dev/tsync-lab/scripts/run-ptp4l.sh TSYNC-2026-04
Restart=on-failure
RestartSec=5

[Install]
WantedBy=multi-user.target
```

`phc2sys` 는 **`ptp4l` 이 뜬 뒤**에:

```ini
[Unit]
Description=PHC to system clock (tsync-lab)
After=tsync-lidar-ptp4l.service
Requires=tsync-lidar-ptp4l.service

[Service]
Type=simple
ExecStart=/home/nx/works/sensing-grabber/dev/tsync-lab/scripts/run-phc2sys.sh TSYNC-2026-04
Restart=on-failure
RestartSec=5

[Install]
WantedBy=multi-user.target
```

적용: `sudo systemctl daemon-reload` → `sudo systemctl enable --now tsync-lidar-ptp4l.service` 등.

**그래버용 `timesync_ptp_master.sh`** 는 **별 유닛**으로 두거나, **위 라이다 유닛보다 먼저** 실행되게 `Before=` / 셸 래퍼 한 파일에서 순서 호출.

### 5.3 한 방에 띄우는 최소 셸 (수동 부팅 후)

`dev/tsync-lab/scripts/start-lidar-ptp-after-grabber.sh` 예시:

```bash
#!/usr/bin/env bash
set -euo pipefail
LAB=/home/nx/works/sensing-grabber/dev/tsync-lab/scripts
# 1) 그래버 망 (필요 시)
# sudo "$COAX_PATH/timesync_ptp_master.sh" enx8cae4ceb16d6
# 2) 라이다 망 GM 복구 (timesync 가 ptp4l 을 죽였으므로 반드시 재실행)
sudo "$LAB/run-ptp4l.sh" TSYNC-2026-04 &
sleep 2
sudo "$LAB/run-phc2sys.sh" TSYNC-2026-04 &
```

실제 경로·`timesync` 호출 여부는 현장에 맞게 수정한다.

### 5.4 프로필 확장 (망이 바뀔 때)

1. `profiles/TSYNC-2026-04.env` → `TSYNC-2026-05.env` 복사 후 `PTP_NIC`·IP 힌트 수정.  
2. `conf/ptp4l-master.TSYNC-2026-04.conf` → `ptp4l-master.TSYNC-2026-05.conf` 복사 후 `[인터페이스]` 섹션·`domainNumber` 수정.  
3. `./run-ptp4l.sh TSYNC-2026-05` 로 실행.

### 5.5 bag 직전 점검 + 동시 녹화 (스크립트)

**점검:** [`scripts/pre_bag_check.sh`](scripts/pre_bag_check.sh) — `tsync-lidar-ptp4l`·`tsync-lidar-phc2sys` 가 **active** 인지, `ros2` 가 **PATH** 에 있는지 확인(실패 시 `systemctl start`·`source` 힌트). 라이다 **웹 Locked**·NTP off 는 **수동** 한 줄 안내. 유닛 이름이 다르면 `TSYNC_PTP4L_UNIT` / `TSYNC_PHC2SYS_UNIT` 환경변수.

**동시 bag:** [`scripts/record_lidar_camera_bag.sh`](scripts/record_lidar_camera_bag.sh) — 위 점검 **통과 후** `ros2 bag record -o … /camera0/image_raw /rslidar_points` 실행(토픽은 `RECORD_TOPICS` 로 덮어쓰기 가능). **먼저** `source /opt/ros/…/setup.bash` 및 `robosense_ws`·`ros2-4cam` 등 **퍼블리시 노드와 같은** `source` 를 맞출 것.

**녹화 뒤:** `ros2 bag info <OUT>`으로 두 토픽 **Messages > 0**; 오프라인 stamp 비교는 [`scripts/bag_header_stamp_sync.py`](scripts/bag_header_stamp_sync.py) (문서 `dev/23` 절).

---

## 체크리스트 (한 페이지)

- [ ] **PTP 잠김 + 시계:** 라이다 **Locked**; PTP+bag 구간 **NTP 끔**; `phc2sys` 로그 **ns~백 ns** (수 ms 튐 없음) — 위 **「PTP 잠김·`phc2sys`·NTP」** 절  
- [ ] STEP4: Lock 전후 짧은 녹화/로그로 포인트 타임스탬프 이상 없음  
- [ ] STEP5: **B안**(`timesync`가 `ptp4l` 안 죽임) **또는** **A안**(`timesync` → `run-ptp4l` 재기동)을 문서·부팅 스크립트에 **한 가지로 고정**  
- [ ] UFW **319/320** 규칙 유지(재설치 시 재적용)  
- [ ] 라이다 웹 **PTP-gPTP·도메인 0** 과 `conf`(L2/P2P gPTP) 일치 유지  
- [ ] (선택) **§5.5** `pre_bag_check.sh` → `record_lidar_camera_bag.sh` → `ros2 bag info` + `bag_header_stamp_sync.py`

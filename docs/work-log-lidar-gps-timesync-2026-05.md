# 라이다 GPS·시간동기 작업 로그 (요약)

## 오늘 진행한 것

- **u-blox Gen9:** `CFG-NMEA-MAINTALKERID` Flash `1-GP` 저장, `Set in Flash` / 경로 혼동 정리. 터미널에서는 여전히 **`$GNRMC`/`$GNGGA`** (멀티 GNSS·NMEA 4.x 동작 가능).
- **Airy 웹:** PPS Locked, **GPRMC Absent**, **Time sync UnLock** — 문서상 GPRMC 전제와 불일치 가능성 정리.
- **`rslidar_sdk`:** `source_pointcloud_ros.hpp`에 **5초 스로틀** 로그 (`msop_utc_s`, `seq`, size, points); `timestamp<=0` 초기 프레임은 로그 생략. (ROS1/ROS2)
- **검증 스크립트·문서:** `dev/tsync-lab/scripts/ros2_bag_pointcloud_stamp_vs_bagtime.py`, 루트 `run_ros2_bag_stamp_vs_bagtime.sh`, `docs/lidar-bag-gps-sync-validation-step3.md` (경로: `robosense_ws` vs 저장소 루트 `dev/...`).
- **bag `session_01`:** 헤더 Unix 스케일, **Δheader ≈ 100 ms (σ≈0.04 ms)**, bag 기록 간격은 지터가 조금 큼, **|Δh−Δb|** 평균 ~2.4 ms — 내부 프레임 시각축은 안정적; **웹 Lock 여부와는 별개**.

## 앞으로 진행할 것

- **RoboSense FAE:** `$GNRMC` 수용 여부, **`$GPRMC` 강제** 가능한 u-blox/모듈 권장 설정 (영문 문의 초안은 대화에서 사용).
- **체크리스트:** 1·2(웹 캡처·README 한 줄) 유지 → **4**(카메라 동시 사건·`bag_header_stamp_sync.py`)·**5**(데이터 티어 T0/T1) 필요 시 보강.
- **운영:** 라이다 웹 **GPS Baud**와 GPS 모듈·**라이다 GPS 입력 UART** 보드레이트 일치 재확인(원하면 u-center 해당 UART).

## 관련 파일

상세 절차(체크리스트 3단계): [`lidar-bag-gps-sync-validation-step3.md`](lidar-bag-gps-sync-validation-step3.md)

| 내용 | 경로 |
|------|------|
| u-center UART **NMEA만**(UBX 끄기) | [`ublox-uart-nmea-only-ucenter.md`](ublox-uart-nmea-only-ucenter.md) |
| PC에서 NMEA **RMC Hz** 모니터 | `dev/tsync-lab/scripts/nmea_rmc_monitor.py`, 루트 `run_nmea_rmc_monitor.sh` |
| bag 헤더 vs 기록 시각 | `dev/tsync-lab/scripts/ros2_bag_pointcloud_stamp_vs_bagtime.py` |
| 래퍼 | `run_ros2_bag_stamp_vs_bagtime.sh` |
| 카메라–라이다 stamp | `dev/tsync-lab/scripts/bag_header_stamp_sync.py` |
| 포인트클라우드 로그 | `robosense_ws/src/rslidar_sdk/src/source/source_pointcloud_ros.hpp` |

**한 줄:** 드라이버·bag 분석만으로는 **GPRMC Lock을 대체 증명할 수 없음**; **FAE·웹 진단**으로 GPS 동기 전제를 닫거나, **T1(미검증 절대시각)** 으로 데이터를 태깅할 것.

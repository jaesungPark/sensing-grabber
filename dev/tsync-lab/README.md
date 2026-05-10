# tsync-lab — PTP/gPTP 실험용 스크립트·설정 (이름만 바꿔 복제)

시행착오를 가정하고, **한 실험 = 프로필 ID 하나**로 묶는다. 바꿀 때는 **폴더 전체를 복사**하거나 `profiles/`·`conf/` 안 파일만 **새 ID로 복제**하면 된다.

## 디렉터리

| 경로 | 역할 |
|------|------|
| `profiles/*.env` | NIC, 도메인, 라이다 IP(문서용), 태스크 ID. **실험마다 파일 하나 추가.** |
| `conf/ptp4l-master.*.conf` | `ptp4l` 설정. 파일명의 `*` 는 프로필 ID와 **동일**하게 맞출 것. |
| `scripts/run-ptp4l.sh` | 선택한 프로필로 `ptp4l` 실행. |
| `scripts/run-phc2sys.sh` | 같은 프로필로 `phc2sys` 실행. |

## 현재 적용 프로필: `TSYNC-2026-04`

- **PC NIC (라이다):** `enp8s0` (192.168.1.102)
- **라이다 IP(참고):** 192.168.1.200 — **PTP는 IP가 아니라 L2**이지만, **같은 /24 망**이면 보통 같은 스위치 세그먼트로 본다.
- **도메인:** 0
- **다음 단계:** 라이다 웹에서 **PTP-GPTP**(또는 팀이 정한 L2 모드) + **도메인 0** 저장 → PC에서 아래 실행 → 라이다 Diagnostic에서 동기 확인.

## 사용법

```bash
cd dev/tsync-lab/scripts
chmod +x run-ptp4l.sh run-phc2sys.sh   # 최초 1회

# 터미널 1
./run-ptp4l.sh TSYNC-2026-04

# 터미널 2 (ptp4l이 뜬 뒤)
./run-phc2sys.sh TSYNC-2026-04
```

인자를 생략하면 기본값 `TSYNC-2026-04` 를 쓴다.

## 새 실험을 쉽게 만드는 법

1. `profiles/TSYNC-2026-04.env` 를 복사해 `profiles/TSYNC-2026-05.env` 등으로 저장한다.  
2. `conf/ptp4l-master.TSYNC-2026-04.conf` 를 같은 이름 규칙으로 복사해 내용에서 **`[enp8s0]`** 등 NIC 섹션과 `domainNumber` 를 수정한다.  
3. `./run-ptp4l.sh TSYNC-2026-05` 로 실행한다.

## 주의

- `ptp4l`·`phc2sys`는 **root** 권한이 필요하다.  
- **본 conf는 실험용 최소 예**이다. 장비가 안 붙으면 배포판 `linuxptp` 예제(`gPTP.cfg`, `automotive-master.cfg` 등)를 **베이스로 합치는 것**이 일반적이다.  
- 그래버가 **192.168.2.x** 등 **다른 L2**에만 있으면, 이 프로필로는 **라이다만** 먼저 맞추고, 그래버 PTP는 **망 통합 후** 별 프로필을 쓴다.

## 그래버 `ptp.log` offset 이 수십억 ns 로 튄 뒤

**원인·대응 요약:** [TROUBLESHOOTING.md](TROUBLESHOOTING.md) 참고. 핵심은 **(1) 1.x 망 GM과 2.x 망 그래버는 L2로 안 보일 수 있음 (2) `ptpd`(UDP E2E) vs `ptp4l`(L2 P2P) 불일치 (3) 이중 마스터** 이다.

## STEP 4–5 (데이터 검증·systemd)

[STEP4-5-운영가이드.md](STEP4-5-운영가이드.md) — MSOP/포인트 검증, **`timesync` 실행 후 `run-ptp4l` 재실행** 순서, systemd 예시, 프로필 복제.

**systemd 실제 파일:** [systemd/README-설치.md](systemd/README-설치.md) — `tsync-lidar-ptp4l.service` / `tsync-lidar-phc2sys.service` 복사·enable 절차.

## 스크립트: bag 스탬프·보정(실험)

| 파일 | 설명 |
|------|------|
| [scripts/verify_timestamp_sync_checklist.sh](scripts/verify_timestamp_sync_checklist.sh) | YAML·ROS 파라미터·bag 요약 |
| [scripts/check_sync_prev_lidar_cam_30hz.py](scripts/check_sync_prev_lidar_cam_30hz.py) 등 | `header.stamp` 겹침·통계 |
| [scripts/estimate_stamp_offset_from_bag.py](scripts/estimate_stamp_offset_from_bag.py) | 겹침 구간에서 **카메라에 더할 `stamp_offset_sec` 후보**(중앙값) |
| [scripts/stamp_offset_republisher.py](scripts/stamp_offset_republisher.py) | 런타임: Image/PointCloud2 **stamp += offset** 재발행 (`rclpy`) |

문서: [docs/camera-lidar-timestamp-sequence.md](../docs/camera-lidar-timestamp-sequence.md) §8.

# CCG3 드라이버 클린 빌드·재로드 — 진행 가이드

공식 개요는 [Readme.md](Readme.md) · 현장 요약은 [bash/SETUP_SUMMARY.md](bash/SETUP_SUMMARY.md) 를 참고한다.  
이 문서는 **“동작이 이상하다”**고 판단했을 때 **같은 커널·소스 기준**으로 **다시 빌드·적용**하는 **순서**만 담는다.

---

## 0) 전제 확인

- **대상:** Sensing GMSL 캡처 카드용 **XDMA + V4L2** (`xdma.ko` 등). **USB 랜(`enx…`) PTP** 문제는 **이 드라이버와 별개** — 동시에 의심되면 `ethtool -T`·`timesync` 를 따로 본다.
- **공식 문서**는 Ubuntu 18.04/20.04 기준. **다른 배포/커널**이면 `linux-headers-$(uname -r)` 설치 여부를 먼저 맞출 것.
- **빌드/로드/초기화**는 **루트·sudo** 권한이 필요하다.

```bash
uname -r
ls /lib/modules/$(uname -r)/build 2>/dev/null || echo "kernel headers may be missing"
```

---

## 1) 캡처/노드가 **사용 중이면** 정리 (선택)

- `guvcview` / `ros2` / `v4l2-ctl` 등이 `/dev/video*` 를 쓰는 중이면 **종료**한 뒤 진행하는 것이 안전하다.
- 드라이버를 **내릴** 때는 [load_modules.sh](bash/load_modules.sh) 가 `rmmod xdma` … 순으로 처리한다(이미 로드된 경우).

---

## 2) 클린 빌드 (Driver 루트)

```bash
cd /path/to/CoaxCapture-CCG3-main/Driver
make clean
make
```

- 상위 [Makefile](Makefile)은 `tools` 와 `xdma_v4l2` 를 빌드한다. `xdma_v4l2/build_xdma.sh` 는 `DecryptMake`가 있으면 그 경로, 없으면 `make` 를 쓴다.
- **기대:** `xdma_v4l2/xdma.ko` 가 **새로 생성/갱신**된다(경로·이름은 빌드 로그로 확인).

**실패 시 흔한 원인:** 커널 헤더 누락, GCC, 커널 버전 불일치. 메시지 전문을 남기고 `make` **첫 오류**부터 잡는다.

---

## 3) 모듈 로드 (bash)

[Readme.md](Readme.md) 절 2.1과 동일.

```bash
cd /path/to/CoaxCapture-CCG3-main/Driver/bash
sudo ./load_modules.sh
```

**기대 출력:** `Pcie driver installed correctly.` / `Video devices were recognized.` / `DONE`  
또는 [Readme.md](Readme.md)에 있는 유사 문구.

**확인:**

```bash
ls -l /dev/video* 2>/dev/null | head
lsmod | grep -E '^xdma'
dmesg | tail -30
```

---

## 4) 카드 초기화 (카메라/트리거 설정)

환경에 맞게 **수정한** 스크립트를 쓴다(예: 첫 번째 카드 `pcie_init_card0.sh`).

```bash
cd /path/to/CoaxCapture-CCG3-main/Driver/bash
sudo ./pcie_init_card0.sh
```

- **실패 시** [Readme.md](Readme.md)는 “드라이버·앱을 다시 빌드”하라고 안내한다. **설정(해상도·`camera_serdes_type`·트리거)** 불일치는 [TROUBLESHOOTING.md](bash/TROUBLESHOOTING.md) 와 [SETUP_SUMMARY.md](bash/SETUP_SUMMARY.md) 를 병행한다.

---

## 5) 동작 확인 (최소)

```bash
# 예: 첫 카메라
guvcview -d /dev/video0
# 또는 프로젝트에 맞는 스트림/ROS 노드
```

- **스캐너/소프트만 이상**하고 **PTP·`enx` 만 이상**하면, **이 가이드만으로는** 그 문제가 해결되지 않을 수 있다.

---

## 6) 재부팅 후(운영)

[SETUP_SUMMARY.md](bash/SETUP_SUMMARY.md) 요지:

1. `sudo ./load_modules.sh`  
2. `sudo ./pcie_init_card0.sh` (또는 사용 중인 카드 스크립트)  
3. 앱/ROS 테스트  

---

## 7) 체크리스트 (한 페이지)

- [ ] `uname -r` 및 (필요 시) `linux-headers` 대응  
- [ ] `make clean` && `make` **성공**, `xdma.ko` 갱신 확인  
- [ ] `sudo ./load_modules.sh` **성공**, `/dev/video0` 등 존재  
- [ ] `sudo ./pcie_init_card0.sh` (또는 동일 역할 스크립트) **성공**  
- [ ] `guvcview` 등으로 **최소 1채널** 이미지 확인  
- [ ] (별도) PTP/이더넷 이슈 — `timesync`·`ethtool -T`·망 구성

---

*문서 추가일: 2026-04. 저장소 경로는 설치 PC에 맞게 바꾼다.*

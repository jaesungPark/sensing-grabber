# 01 — 간단 테스트

## 빌드

```bash
cd ~/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools
g++ -O2 -std=c++17 delay_verify_4ch.cpp -o delay_verify_4ch
```

## 실행 (카드 초기화·비디오 점유 해제 후)

```bash
# fps 기준 기대 오프셋, 저장 → /tmp/cap1/run_* /
sudo ./delay_verify_4ch 20 0.1 30 --save /tmp/cap1

# pcie_init_card0.sh 의 delay(µs)와 동일 기대값, 저장 → /tmp/cap2/run_* /
sudo ./delay_verify_4ch 20 0.1 30 12500 25000 37500 --save /tmp/cap2
```

## Raw 한 장 보기 (프레임 4, cam0)

저장 시 출력되는 `Save directory (this run): ...` 또는 최신 `run_*` 사용.

```bash
cd ~/works/sensing-grabber
./dev/view_delay_raw.sh /tmp/cap1 4 0
```

- `4` = 프레임 번호 (`f00004`)
- `0` = `cam0` (`/dev/video0`)

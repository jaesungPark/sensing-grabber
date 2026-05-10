# 센서 퓨전 선행 준비 (핵심만)

융합 설계 전에 **센서별로 확정할 것**만 정리합니다. 항목은 센서당 2~3개로 제한합니다.

Grabber의 V4L2 타임스탬프·Raw 검증 절차는 [dev/00-timestamp-and-image.md](../dev/00-timestamp-and-image.md)에 위임합니다.

---

## 1. Sensing Grabber + GMSL 카메라

1. **시간**: `timestamp_src`(예: fsync)와 `card_trigger_signal_mode`(내부/외부 트리거)를 기준으로, **V4L2 `DQBUF` 타임스탬프가 무엇을 의미하는지**(절대 시각 vs 트리거/상대 시각) 업체 매뉴얼 또는 측정으로 **한 문장**으로 확정. 초기화 참고: [pcie_init_card0.sh](../CoaxCapture-CCG3-main/Driver/bash/pcie_init_card0.sh).
2. **다채널 정렬**: 외부 TTL 등 사용 시 **채널 간 지연(µs)** 이 레지스터 설정과 재현되는지, [delay_verify_4ch](../CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools/delay_verify_4ch.cpp) / [stream_capture.sh](../CoaxCapture-CCG3-main/Driver/test/stream_capture.sh) 기준 **PASS 조건을 한 줄**로 문서화(목표 허용 오차 포함).
3. **기하**: 카메라별 **내부 파라미터**와 **차량(또는 LiDAR) 좌표계 대외부 파라미터**를 얻을 **계측 방법**만 결정(수치는 측정 후 기입).

---

## 2. LiDAR (Airy)

1. **시간**: 포인트(또는 스캔/패킷)의 **타임스탬프 기준**(센서 클록, PTP, 호스트 수신 시각 등)과, **한 주기 내** 포인트 보간이 필요한지 여부.
2. **동기**: **외부 트리거·PPS·PTP** 중 실제로 쓸 경로를 정하고, Grabber/GPS와 **동일 펄스 또는 동일 시간 도메인**으로 맞출 수 있는지 확인.
3. **기하**: LiDAR **본체 → 차량(또는 기준 센서)** 외부 파라미터를 확정할 **방법 하나**(예: 타깃 기반, 핸드아이)를 선택.

---

## 3. GPS (u-blox ZED-F9P-04B)

1. **시간**: **PPS 엣지**와 **NMEA/UBX** 메시지의 관계(정수 초·나노초 정렬), 융합 파이프라인에서 **마스터 시계**로 쓸지 여부.
2. **데이터율**: 위치·속도·시간을 넣을 **목표 Hz**와 허용 **전달 지연**(예: 10 Hz, 수 ms)을 한 줄로 적기.
3. **기준**: RTK/기지국 **유무**와 그에 따른 **절대 위치 정확도 요구**(수치는 현장에서 기입).

---

## 4. 공통 — 단일 타임라인

카메라 ts ↔ LiDAR ts ↔ GPS/PPS를 맞출 **오프셋 1회 측정** 절차(예: 공통 이벤트 또는 동기 펄스 기준, 기록 포맷)를 3~4문장으로만 적고 유지합니다. PTP 상세는 저장소의 `CoaxCapture-CCG3-main/Driver/bash/timesync_pc_ptp.sh`, `ptp_master_fix.sh` 등 기존 스크립트를 참고합니다.

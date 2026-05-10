# 00 — V4L2 타임스탬프와 Raw 이미지 정렬

## 목적

`delay_verify_4ch`는 4채널이 **같은 트리거 주기 안에서 설정된 상대 지연(또는 90° 스텝)** 을 만족하는 프레임끼리 묶은 뒤, 그 순간의 **드라이버 타임스탬프**와 **픽셀 버퍼**를 함께 남기기 위한 도구입니다.

## 구현 요약

- **VIDIOC_G_FMT**: 캡처 해상도·픽셀 포맷(FourCC) 확인 후 세션 메타데이터로 기록.
- **VIDIOC_DQBUF `bytesused`**: 실제 유효 바이트 수만큼만 Raw 파일에 기록(패딩 제외).
- **Raw 저장**: PASS인 프레임 세트에 한해, `QBUF` 전에 MMAP 영역을 파일로 저장.
- **옵션 `--save <base_dir>`**: 매 실행마다 `base_dir/run_YYYYMMDD_HHMMSS_PID/` 를 새로 만들고, 그 안에 `manifest.csv` + `format.txt` + `frame_*_cam*_ts_*.raw` 만 저장(이전 실행과 섞이지 않음).

## 실행 예

`--save` 사용 시 시작 로그에 `Save directory (this run): ...` 가 한 번 출력됩니다. Raw는 **그 하위 폴더** 기준으로 ffplay 하면 됩니다.

```bash
cd CoaxCapture-CCG3-main/Driver/tools/pcie_zu_tools
g++ -O2 -std=c++17 delay_verify_4ch.cpp -o delay_verify_4ch

# 로그만 (기존과 동일)
sudo ./delay_verify_4ch 20 0.1 30

# PASS 프레임만 Raw 저장 → 예: /tmp/cap1/run_20250326_153045_12345/
sudo ./delay_verify_4ch 20 0.1 30 --save /tmp/cap1

# pcie_init_card0.sh delay와 동일 기대값 + 저장
sudo ./delay_verify_4ch 20 0.1 30 12500 25000 37500 --save /tmp/cap2
```

### Raw 미리보기 (ffplay)

`format.txt`의 해상도·포맷에 맞추고, 생성된 `run_*` 폴더 안의 파일 경로를 지정합니다.

```bash
ffplay -f rawvideo -pixel_format uyvy422 -video_size 1920x1536 \
  -i /tmp/cap1/run_20250326_153045_12345/f00000_cam0_ts....raw
```

### 인덱스만으로 보기 (`ts` 복사 불필요)

파일명은 `fNNNNN_camM_ts....raw` 형태입니다. **프레임 번호 N**과 **cam M**만 알면 셸 글로브로 `ts` 부분을 생략할 수 있습니다.

**특정 `run_*` 폴더가 정해진 경우:**

```bash
RUN=/tmp/cap1/run_20250326_153045_12345
FRAME=4    # → f00004
CAM=0

ffplay -f rawvideo -pixel_format uyvy422 -video_size 1920x1536 \
  -i "$RUN"/f$(printf '%05d' "$FRAME")_cam${CAM}_*.raw
```

**`base_dir`만 알고 최신 실행 폴더를 쓰는 경우:**

```bash
BASE=/tmp/cap1
RUN=$(ls -td "$BASE"/run_* 2>/dev/null | head -1)
FRAME=4
CAM=0

ffplay -f rawvideo -pixel_format uyvy422 -video_size 1920x1536 \
  -i "$RUN"/f$(printf '%05d' "$FRAME")_cam${CAM}_*.raw
```

`manifest.csv`의 `frame` 열이 위의 **FRAME**, `cam` 열이 **CAM** 과 대응합니다.

**헬퍼 스크립트** ([view_delay_raw.sh](view_delay_raw.sh)): `format.txt`에서 해상도·FourCC를 읽고, 프레임·cam만 넘깁니다.

```bash
chmod +x dev/view_delay_raw.sh
./dev/view_delay_raw.sh /tmp/cap1 4 0
# 또는 run 디렉터리 직접 지정
./dev/view_delay_raw.sh /tmp/cap1/run_20250326_153045_12345 4 0
# format.txt 없을 때만 수동 (width height [pixel_format])
./dev/view_delay_raw.sh /tmp/cap1 4 0 1920 1536 uyvy422
```

## 트리거·캡처·이미지 비교 분석에 대한 해석

- **맞는 점**: 파일명·manifest에 들어가는 **타임스탬프는 V4L2가 프레임 완료 시 기록한 값**과 일치합니다. Raw는 그 버퍼의 픽셀입니다. 따라서 “**설정한 채널 간 지연을 만족하는 프레임 쌍**”과 “**그때의 영상**”을 **동일 프로세스·동일 DQBUF** 기준으로 묶어 증거를 남기는 방법으로는 **올바른 방향**입니다.
- **완벽하지 않은 부분**:
  - 타임스탬프 의미는 `pcie_init_card0.sh`의 `timestamp_src`(fsync/vsync 등)에 좌우됩니다. **절대 시각(PTP wall clock)** 과 1:1이 아닐 수 있습니다.
  - **롤링 셔터·노출**은 픽셀 상의 “장면 시각”과 타임스탬프에 소량의 체감 오차를 줄 수 있습니다.
  - **스톱워치/Guvcview**로 본 화면과는 다릅니다(별도 앱·디스플레이 지연).

즉, **센서·드라이버·트리거 설정 검증**에는 유용하고, **융합 파이프라인의 최종 ground truth**로 쓰려면 PTP·`timestamp_src` 정의를 업체와 맞춘 뒤 보강하는 것이 좋습니다.

## 센서 퓨전으로 가는 순서 제안

1. **단일 채널**: 타임스탬프 단조·프레임 드롭 없음 확인.
2. **다채널(본 도구)**: PASS율·Raw·manifest로 **상대 지연** 재현성 확인.
3. **외부 기준 정렬**: PTP 또는 하드웨어 타임코어와 V4L2 ts의 **오프셋·드리프트** 측정(업체 스펙).
4. **표현 변환**: 동일 시각 기준으로 보정된 타임라인에 맞춰 **캘리브레이션·동기 버퍼** 설계.
5. **퓨전 알고리즘**: 위 타임라인 위에서 association / Kalman / factor graph 등 적용.

Raw 저장은 2~3단계의 **측정·디버그**에 특히 유효하며, 퓨전 자체는 **시간 기준 합의(3~4)** 가 선행되면 구현·평가가 수월합니다.

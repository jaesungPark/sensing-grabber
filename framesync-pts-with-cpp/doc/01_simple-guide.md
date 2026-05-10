# GMSL2 멀티 카메라 시스템 Frame Sync 가이드 (C++)

## 📋 목차
1. [시스템 개요](#1-시스템-개요)
2. [PTS 설정 및 전달](#2-pts-설정-및-전달)
3. [버퍼 및 큐 구조](#3-버퍼-및-큐-구조)
4. [이미지 저장 프로세스](#4-이미지-저장-프로세스)
5. [핵심 포인트](#5-핵심-포인트)
6. [검증 결과 예시](#6-검증-결과-예시)

---

## 1. 시스템 개요

### 1.1 전체 아키텍처

```mermaid
graph LR
    A[GMSL2 카메라] --> B[MAX9296<br/>Deserializer]
    B --> C[V4L2 드라이버<br/>PTS 설정]
    C --> D[GStreamer<br/>v4l2src]
    D --> E[tee 분기]
    E --> F1[appsink sink_pts<br/>PTS 수집]
    E --> F2[appsink sink_image<br/>이미지 저장]
    F1 --> G[C++ CameraManager<br/>on_new_pts]
    F2 --> H[C++ CameraManager<br/>on_new_image]
    H --> I[JPEG 파일 저장]
    
    style A fill:#e1f5ff
    style B fill:#fff4e1
    style C fill:#ffe1f5
    style D fill:#e1ffe1
    style E fill:#e1ffe1
    style F1 fill:#e1ffe1
    style F2 fill:#e1ffe1
    style G fill:#f5e1ff
    style H fill:#f5e1ff
    style I fill:#ffe1e1
```

### 1.2 핵심 구성 요소

| 구성 요소 | 역할 | 위치 |
|----------|------|------|
| **GMSL2** | 고속 시리얼 통신 | 하드웨어 |
| **V4L2 드라이버** | 프레임 수신 및 PTS 설정 | 커널 공간 |
| **GStreamer** | 멀티미디어 파이프라인 | 사용자 공간 |
| **CameraManager** | 카메라별 관리 클래스 | C++ 애플리케이션 |
| **nvvidconv/nvjpegenc** | 하드웨어 가속 인코딩 | GStreamer 플러그인 |

---

## 2. PTS 설정 및 전달

### 2.1 PTS 생성 흐름

```mermaid
sequenceDiagram
    participant HW as 하드웨어<br/>센서
    participant V4L2 as V4L2 드라이버
    participant GST as GStreamer
    participant Tee as tee 분기
    participant PTSApp as appsink sink_pts
    participant Cpp as C++ on_new_pts
    participant ImageApp as appsink sink_image
    participant CppImg as C++ on_new_image
    
    HW->>V4L2: 프레임 캡처
    V4L2->>V4L2: VIDIOC_DQBUF<br/>PTS 설정 struct timeval
    V4L2->>GST: 버퍼 + PTS 전달
    Note over GST: do-timestamp=true<br/>V4L2 타임스탬프를 PTS로 사용
    GST->>Tee: 버퍼 + PTS 전달
    Tee->>PTSApp: 버퍼 + PTS (PTS 수집용)
    Tee->>ImageApp: 버퍼 + PTS (이미지 저장용)
    PTSApp->>Cpp: on_new_pts 콜백<br/>buffer.pts
    ImageApp->>CppImg: on_new_image 콜백<br/>buffer.pts
    Cpp->>Cpp: pts_ms = buffer.pts / 1000000.0<br/>CSV 파일 기록
    CppImg->>CppImg: pts_ms = buffer.pts / 1000000.0<br/>이미지 파일명 생성
```

### 2.2 PTS 설정 위치

```
[CMOS 센서] 
    ↓ (프레임 캡처)
[V4L2 드라이버] ← PTS 설정 지점 (VIDIOC_DQBUF)
    ↓ (do-timestamp=true)
[GStreamer v4l2src] ← PTS 전달
    ↓ (tee 분기)
[appsink sink_pts] ← PTS 수집 (on_new_pts)
[appsink sink_image] ← 이미지 저장 (on_new_image)
    ↓
[C++ CameraManager] ← PTS 사용
```

**핵심**: PTS는 **V4L2 드라이버에서 설정**되며, `do-timestamp=true` 설정으로 GStreamer가 V4L2의 하드웨어 타임스탬프를 PTS로 사용합니다. `tee`로 파이프라인을 분기하여 PTS 수집과 이미지 저장을 독립적으로 처리합니다.

---

## 3. 버퍼 및 큐 구조

### 3.1 5계층 버퍼 구조

```mermaid
graph TD
    A[V4L2 버퍼<br/>3-4개/채널<br/>커널 공간] --> B[GStreamer v4l2src<br/>2-3개]
    B --> C[GStreamer tee<br/>분기]
    C --> D1[queue PTS<br/>100개 버퍼]
    C --> D2[queue Image<br/>30개 버퍼]
    D1 --> E1[appsink sink_pts<br/>max-buffers=1]
    D2 --> E2[appsink sink_image<br/>max-buffers=5]
    E1 --> F[C++ on_new_pts<br/>CSV 기록]
    E2 --> G[C++ on_new_image<br/>JPEG 저장]
    
    style A fill:#ffe1f5
    style B fill:#e1ffe1
    style C fill:#e1ffe1
    style D1 fill:#e1ffe1
    style D2 fill:#e1ffe1
    style E1 fill:#e1ffe1
    style E2 fill:#e1ffe1
    style F fill:#f5e1ff
    style G fill:#f5e1ff
```

### 3.2 각 계층의 역할

| 계층 | 크기 | 역할 | 특징 |
|------|------|------|------|
| **V4L2 버퍼** | 3-4개 | 하드웨어 프레임 저장 | 커널 공간, MMAP |
| **GStreamer queue (PTS)** | 100개 | PTS 수집용 버퍼링 | 지터 흡수 |
| **GStreamer queue (Image)** | 30개 | 이미지 저장용 버퍼링 | 하드웨어 인코딩 전 버퍼링 |
| **appsink sink_pts** | 1개 | PTS 수집 전 버퍼링 | `drop=true` 시 블로킹 없음 |
| **appsink sink_image** | 5개 | 이미지 저장 전 버퍼링 | `drop=true` 시 블로킹 없음 |

---

## 4. 이미지 저장 프로세스

### 4.1 C++ 콜백 처리 흐름

```mermaid
graph LR
    A[GStreamer<br/>appsink sink_image] -->|콜백| B[C++ on_new_image]
    B -->|PTS 추출| C[동기화 기준 확인]
    C -->|sync_base 이후| D[프레임 번호 계산]
    D -->|max_frame_number 체크| E[JPEG 버퍼 추출]
    E -->|파일명 생성| F[0001_0000.00ms.jpg]
    F -->|디스크 저장| G[JPEG 파일]
    
    style B fill:#f5e1ff
    style E fill:#fff4e1
    style F fill:#fff4e1
    style G fill:#ffe1e1
```

### 4.2 처리 단계

1. **on_new_image 콜백** (GStreamer appsink)
   - PTS 추출 및 동기화 기준 확인
   - `sync_base_pts` 이후 프레임만 처리
   - 프레임 번호 계산 (`image_frame_counter`)
   - `max_frame_number` 체크

2. **JPEG 버퍼 추출**
   - `nvjpegenc`로 인코딩된 JPEG 데이터 추출
   - GStreamer 버퍼에서 직접 읽기

3. **파일 저장**
   - 파일명 형식: `0001_0000.00ms.jpg`
   - 상대 PTS 기준 (첫 프레임 = 0.00ms)
   - 동기 저장 (콜백 내에서 직접 저장)

### 4.3 Python 버전과의 차이점

| 항목 | Python 버전 | C++ 버전 |
|------|------------|----------|
| **저장 방식** | 비동기 워커 쓰레드 + 큐 | 동기 저장 (콜백 내) |
| **이미지 변환** | OpenCV YUV → RGB | 하드웨어 인코딩 (nvjpegenc) |
| **파이프라인** | 단일 appsink | 두 개의 appsink (tee 분기) |
| **파일명 형식** | `frame_0001_pts_16.98ms.jpg` | `0001_0000.00ms.jpg` |

---

## 5. 핵심 포인트

### 5.1 PTS 설정

- **위치**: V4L2 드라이버 (커널 공간)
- **시점**: `VIDIOC_DQBUF` 호출 시
- **형식**: `struct timeval` (하드웨어 타임스탬프)
- **전달**: `do-timestamp=true`로 GStreamer가 PTS로 사용
- **분기**: `tee`로 PTS 수집과 이미지 저장 분리

### 5.2 버퍼 관리

- **V4L2 버퍼**: 각 `/dev/video` 디바이스마다 독립적 (3-4개)
- **GStreamer queue (PTS)**: 100개 버퍼로 지터 흡수
- **GStreamer queue (Image)**: 30개 버퍼로 하드웨어 인코딩 전 버퍼링
- **appsink sink_pts**: 1개 (PTS 수집용, 최소 버퍼)
- **appsink sink_image**: 5개 (이미지 저장용)

### 5.3 동기화 검증

1. **첫 프레임 동기화**
   - 모든 카메라의 첫 프레임 PTS 수집
   - `sync_base_pts = max(first_frame_pts)` 설정
   - `sync_base_pts` 이후 프레임만 저장

2. **PTS 차이 계산**
   - `diff = abs(cam0_pts - cam1_pts)`
   - 통계 계산 (평균, 최대, 표준편차)
   - CSV 파일 저장

3. **프레임 번호 제한**
   - `max_frame_number` 기반 제한
   - 목표 시간에 맞춰 정확한 프레임 수 저장
   - 예: 1초 = 30프레임, 5초 = 150프레임, 10초 = 300프레임

### 5.4 성능 최적화

| 항목 | 설정값 | 목적 |
|------|--------|------|
| **appsink sink_pts max-buffers** | 1개 | PTS 수집 최소화 |
| **appsink sink_image max-buffers** | 5개 | 이미지 저장 안정성 |
| **GStreamer queue (PTS)** | 100개 | 지터 흡수 |
| **GStreamer queue (Image)** | 30개 | 하드웨어 인코딩 전 버퍼링 |
| **하드웨어 가속** | nvvidconv + nvjpegenc | I/O 블로킹 최소화 |

---

## 6. 주요 설정

### 6.1 GStreamer 파이프라인

```cpp
// 이미지 저장 활성화 시
"v4l2src device=/dev/video0 do-timestamp=true ! "
"video/x-raw ! "
"nvvidconv ! video/x-raw,format=I420 ! "
"tee name=t "
"t. ! queue max-size-buffers=30 ! "
"nvjpegenc ! "
"appsink name=sink_image emit-signals=true max-buffers=5 drop=true sync=false "
"t. ! queue max-size-buffers=100 ! "
"appsink name=sink_pts emit-signals=true max-buffers=1 drop=true sync=false"
```

### 6.2 CameraManager 클래스 구조

```cpp
class CameraManager {
    // PTS 수집
    static GstFlowReturn on_new_pts(GstElement* sink, gpointer user_data);
    
    // 이미지 저장
    static GstFlowReturn on_new_image(GstElement* sink, gpointer user_data);
    
    // 동기화 기준 설정
    void setSyncBasePTS(double sync_base);
    
    // 프레임 번호 제한
    void setMaxFrameNumber(int max_frame);
};
```

---

## 7. 요약

### ✅ 핵심 특징

1. **하드웨어 동기화**: GMSL2 + MAX9296의 동기화
2. **정확한 PTS**: V4L2 하드웨어 타임스탬프 사용
3. **파이프라인 분기**: tee로 PTS 수집과 이미지 저장 분리
4. **하드웨어 가속**: nvvidconv + nvjpegenc로 I/O 블로킹 최소화
5. **정확한 프레임 수**: max_frame_number 기반 제한
6. **검증 가능**: PTS 기반 동기화 분석 및 CSV 저장

### 📊 데이터 흐름

```
GMSL2 → V4L2 (PTS 설정) → GStreamer (PTS 전달) → tee 분기
                                                      ↓
                                    ┌─────────────────┴─────────────────┐
                                    ↓                                   ↓
                            appsink sink_pts                    appsink sink_image
                                    ↓                                   ↓
                            C++ on_new_pts                      C++ on_new_image
                                    ↓                                   ↓
                            CSV 파일 기록                        JPEG 파일 저장
```

### 🔍 검증 항목

- 평균 PTS 차이
- 최대 차이
- 표준편차
- 프레임 간격 변동성 (10ms 초과 분석)
- 첫 프레임 동기화
- 프레임 수 정확도 (목표 시간 대비)

---

## 6. 검증 결과 예시

### 6.1 실제 검증 결과 (10초 캡처)

#### 📋 상세 Timestamp 로그 (처음 33개 프레임, 약 1초)

```
Frame CAM0 CAM1 CAM2 CAM3 CAM4 CAM5 최대차이
    1     0.00     0.00     0.00     0.00     0.00     0.00     0.00
    2    33.36    33.34    33.32    33.35    33.35    33.33     0.04
    3    66.73    66.75    66.73    66.74    66.74    66.74     0.02
    4   100.02   100.02   100.01   100.02   100.01    99.99     0.03
    5   133.33   133.35   133.34   133.33   133.33   133.34     0.02
    6   166.66   166.69   166.66   166.68   166.66   166.67     0.03
    7   200.02   200.02   200.02   200.01   200.00   200.00     0.02
    8   233.35   233.35   233.35   233.33   233.33   233.34     0.02
    9   266.67   266.68   266.67   266.67   266.67   266.67     0.01
   10   300.01   300.02   300.01   299.99   300.00   300.00     0.03
   11   333.35   333.35   333.36   333.34   333.33   333.34     0.03
   12   366.67   366.69   366.68   366.68   366.67   366.70     0.03
   13   400.01   400.02   400.02   400.01   400.01   400.01     0.01
   14   433.35   433.35   433.36   433.34   433.36   433.34     0.02
   15   466.67   466.69   466.68   466.70   466.68   466.68     0.03
   16   500.01   500.02   500.01   500.01   500.01   500.02     0.01
   17   533.34   533.35   533.34   533.33   533.34   533.33     0.02
   18   566.66   566.69   566.67   566.68   566.67   566.68     0.03
   19   600.01   600.02   600.01   600.01   600.01   600.02     0.01
   20   633.34   633.34   633.34   633.33   633.33   633.34     0.01
   21   666.66   666.68   666.67   666.67   666.65   666.66     0.03
   22   700.01   700.01   700.01   700.00   699.99   700.00     0.02
   23   733.37   733.37   733.36   733.33   733.33   733.34     0.04
   24   766.70   766.73   766.71   766.71   766.76   766.72     0.06
   25   800.06   800.03   800.04   800.01   800.05   800.02     0.05
   26   833.35   833.37   833.37   833.36   833.36   833.54     0.19
   27   866.69   866.72   866.68   866.69   866.69   866.69     0.04
   28   900.03   900.05   900.04   900.04   900.04   900.05     0.02
   29   933.37   933.38   933.37   933.37   933.38   933.37     0.01
   30   966.74   966.73   966.70   966.70   966.69   966.70     0.05
   31  1000.06  1000.07  1000.05  1000.06  1000.05  1000.06     0.02
   32  1033.37  1033.38  1033.36  1033.36  1033.37  1033.37     0.02
   33  1066.71  1066.72  1066.67  1066.68  1066.68  1066.69     0.05
```

#### 📊 Frame Sync 통계

```
평균 PTS 차이: 0.03ms
최대 차이: 0.19ms
최소 차이: 0.00ms
표준편차: 0.03ms
실제 프레임 수: CAM0=300개, CAM1=300개, CAM2=300개, CAM3=300개, CAM4=300개, CAM5=300개
총 프레임 수: 1800개 (각 카메라별 합계)
```

#### 🎯 33ms 기준 ±10ms 범위 벗어남 분석

```
33ms 기준 ±10ms 범위 벗어남: 0개 / 1794개 (프레임 간격 개수)
비율: 0.00%
```

### 6.2 Python 분석 스크립트 결과

`analyze_csv_pts.py` 스크립트를 실행하면 Excel 파일과 그래프가 생성됩니다:

```
📋 주요 통계:
   평균 프레임 간격: 33.33ms
   평균 카메라 간 차이: 0.13ms
   최대 카메라 간 차이: 6.50ms
   프레임 간격 오류: 0개 (0.00%)
```

**생성되는 파일:**
- `excel/csv_pts_analysis_YYYYMMDD_HHMMSS.xlsx`: 상세 통계 및 그래프
- `charts/frame_interval_chart.png`: 프레임 간격 차트
- `charts/pts_difference_chart.png`: 카메라 간 PTS 차이 차트
- `charts/average_interval_bar_chart.png`: 평균 간격 막대 그래프

### 6.3 검증 결과 해석

#### ✅ 우수한 동기화 성능

1. **평균 PTS 차이: 0.03ms**
   - 6개 카메라 간 평균 차이가 0.03ms로 매우 우수
   - 목표인 10ms 이내 동기화를 크게 달성

2. **최대 차이: 0.19ms**
   - 전체 캡처 구간에서 최대 차이가 0.19ms
   - 하드웨어 동기화가 정확하게 작동함을 확인

3. **프레임 간격 정확도: 0.00% 오류**
   - 33ms 기준 ±10ms 범위를 벗어난 프레임이 0개
   - 안정적인 30fps 프레임 레이트 유지

4. **프레임 수 정확도: 100%**
   - 10초 캡처 시 목표 300프레임 정확히 저장
   - 모든 카메라에서 동일한 프레임 수 보장

#### 📈 성능 지표 요약

| 지표 | 목표 | 실제 결과 | 평가 |
|------|------|----------|------|
| 평균 PTS 차이 | < 10ms | 0.03ms | ✅ 우수 |
| 최대 PTS 차이 | < 10ms | 0.19ms | ✅ 우수 |
| 프레임 간격 오류율 | < 1% | 0.00% | ✅ 우수 |
| 프레임 수 정확도 | 100% | 100% | ✅ 우수 |

---

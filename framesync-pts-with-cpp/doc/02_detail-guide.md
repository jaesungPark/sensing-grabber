# GMSL2 → V4L2 → GStreamer → C++ 시스템 아키텍처 가이드

## 목차
1. [전체 시스템 플로우차트](#1-전체-시스템-플로우차트)
2. [PTS 설정 및 전달 시퀀스](#2-pts-설정-및-전달-시퀀스)
3. [버퍼 및 큐 구조](#3-버퍼-및-큐-구조)
4. [이미지 저장 및 검증 프로세스](#4-이미지-저장-및-검증-프로세스)
5. [핵심 사항 요약](#5-핵심-사항-요약)

---

## 1. 전체 시스템 플로우차트

### 1.1 하드웨어 → 소프트웨어 아키텍처

```mermaid
graph TB
    subgraph "하드웨어 레벨"
        CAM0[Camera 0<br/>CMOS 센서]
        CAM1[Camera 1<br/>CMOS 센서]
        CAMN[Camera N<br/>CMOS 센서]
        
        SER0[MAX9295<br/>Serializer 0]
        SER1[MAX9295<br/>Serializer 1]
        SERN[MAX9295<br/>Serializer N]
        
        CAM0 --> SER0
        CAM1 --> SER1
        CAMN --> SERN
        
        SER0 --> CABLE[GMSL2 케이블]
        SER1 --> CABLE
        SERN --> CABLE
    end
    
    subgraph "디시리얼라이저"
        DES[MAX9296<br/>Deserializer<br/>GMSL2 → MIPI CSI-2]
        CABLE --> DES
    end
    
    subgraph "V4L2 커널 드라이버"
        V4L0[/dev/video0<br/>버퍼 풀 3-4개]
        V4L1[/dev/video1<br/>버퍼 풀 3-4개]
        V4LN[/dev/videoN<br/>버퍼 풀 3-4개]
        
        DES --> V4L0
        DES --> V4L1
        DES --> V4LN
        
        V4L0 --> PTS0[PTS 설정<br/>struct timeval]
        V4L1 --> PTS1[PTS 설정<br/>struct timeval]
        V4LN --> PTSN[PTS 설정<br/>struct timeval]
    end
    
    subgraph "GStreamer 파이프라인"
        GST0[v4l2src<br/>do-timestamp=true]
        GST1[v4l2src<br/>do-timestamp=true]
        GSTN[v4l2src<br/>do-timestamp=true]
        
        PTS0 --> GST0
        PTS1 --> GST1
        PTSN --> GSTN
        
        GST0 --> NVVID0[nvvidconv<br/>I420 변환]
        GST1 --> NVVID1[nvvidconv<br/>I420 변환]
        GSTN --> NVVIDN[nvvidconv<br/>I420 변환]
        
        NVVID0 --> TEE0[tee 분기]
        NVVID1 --> TEE1[tee 분기]
        NVVIDN --> TEEN[tee 분기]
        
        TEE0 --> QUEUE_PTS0[queue PTS<br/>100개 버퍼]
        TEE0 --> QUEUE_IMG0[queue Image<br/>30개 버퍼]
        TEE1 --> QUEUE_PTS1[queue PTS<br/>100개 버퍼]
        TEE1 --> QUEUE_IMG1[queue Image<br/>30개 버퍼]
        TEEN --> QUEUE_PTSN[queue PTS<br/>100개 버퍼]
        TEEN --> QUEUE_IMGN[queue Image<br/>30개 버퍼]
        
        QUEUE_PTS0 --> APP_PTS0[appsink sink_pts<br/>max-buffers=1]
        QUEUE_IMG0 --> NVJPG0[nvjpegenc<br/>quality=70]
        NVJPG0 --> APP_IMG0[appsink sink_image<br/>max-buffers=5]
        
        QUEUE_PTS1 --> APP_PTS1[appsink sink_pts<br/>max-buffers=1]
        QUEUE_IMG1 --> NVJPG1[nvjpegenc<br/>quality=70]
        NVJPG1 --> APP_IMG1[appsink sink_image<br/>max-buffers=5]
        
        QUEUE_PTSN --> APP_PTSN[appsink sink_pts<br/>max-buffers=1]
        QUEUE_IMGN --> NVJPGN[nvjpegenc<br/>quality=70]
        NVJPGN --> APP_IMGN[appsink sink_image<br/>max-buffers=5]
    end
    
    subgraph "C++ 애플리케이션"
        MAIN[메인 쓰레드<br/>CameraManager]
        CALLBACK_PTS[on_new_pts 콜백<br/>PTS 수집]
        CALLBACK_IMG[on_new_image 콜백<br/>이미지 저장]
        CSV[CSV 파일<br/>PTS 기록]
        JPEG[JPEG 파일<br/>이미지 저장]
        
        APP_PTS0 --> CALLBACK_PTS
        APP_PTS1 --> CALLBACK_PTS
        APP_PTSN --> CALLBACK_PTS
        
        APP_IMG0 --> CALLBACK_IMG
        APP_IMG1 --> CALLBACK_IMG
        APP_IMGN --> CALLBACK_IMG
        
        CALLBACK_PTS --> CSV
        CALLBACK_IMG --> JPEG
        
        MAIN --> CALLBACK_PTS
        MAIN --> CALLBACK_IMG
    end
    
    style CAM0 fill:#e1f5ff
    style CAM1 fill:#e1f5ff
    style CAMN fill:#e1f5ff
    style DES fill:#fff4e1
    style V4L0 fill:#ffe1f5
    style V4L1 fill:#ffe1f5
    style V4LN fill:#ffe1f5
    style GST0 fill:#e1ffe1
    style GST1 fill:#e1ffe1
    style GSTN fill:#e1ffe1
    style TEE0 fill:#e1ffe1
    style TEE1 fill:#e1ffe1
    style TEEN fill:#e1ffe1
    style MAIN fill:#f5e1ff
    style CALLBACK_PTS fill:#f5e1ff
    style CALLBACK_IMG fill:#f5e1ff
```

---

## 2. PTS 설정 및 전달 시퀀스

### 2.1 PTS 생성 및 전달 흐름

```mermaid
sequenceDiagram
    participant Sensor as CMOS 센서
    participant Deser as MAX9296<br/>Deserializer
    participant V4L2 as V4L2 드라이버<br/>커널
    participant GST as GStreamer<br/>v4l2src
    participant NVVID as nvvidconv
    participant Tee as tee 분기
    participant QueuePTS as queue PTS
    participant QueueIMG as queue Image
    participant AppPTS as appsink sink_pts
    participant AppIMG as appsink sink_image
    participant CppPTS as C++ on_new_pts
    participant CppIMG as C++ on_new_image
    
    Note over Sensor,CppIMG: Frame N 처리 T=0ms
    Sensor->>Deser: 프레임 캡처 하드웨어 동기화
    Deser->>V4L2: MIPI CSI-2 전송
    V4L2->>V4L2: 버퍼에 저장<br/>VIDIOC_DQBUF 대기
    
    GST->>V4L2: VIDIOC_DQBUF 호출
    V4L2->>V4L2: struct timeval 설정<br/>하드웨어 타임스탬프
    V4L2-->>GST: 버퍼 반환 + PTS
    
    Note over GST: do-timestamp=true<br/>V4L2 타임스탬프를 PTS로 사용
    GST->>GST: PTS 변환<br/>나노초 단위
    GST->>NVVID: 버퍼 + PTS 전달
    NVVID->>NVVID: I420 포맷 변환
    NVVID->>Tee: 버퍼 + PTS 전달
    
    Tee->>QueuePTS: 버퍼 + PTS PTS 수집용
    Tee->>QueueIMG: 버퍼 + PTS 이미지 저장용
    
    QueuePTS->>AppPTS: 버퍼 + PTS 전달
    QueueIMG->>AppIMG: 버퍼 + PTS 전달
    
    AppPTS->>CppPTS: on_new_pts 콜백
    AppIMG->>CppIMG: on_new_image 콜백
    
    CppPTS->>CppPTS: pts_ms = buffer.pts / 1000000.0
    CppPTS->>CppPTS: CSV 파일 기록
    
    CppIMG->>CppIMG: pts_ms = buffer.pts / 1000000.0
    CppIMG->>CppIMG: JPEG 파일 저장
    
    Note over Sensor,CppIMG: Frame N+1 처리 T=33ms
    Sensor->>Deser: 프레임 캡처
    Deser->>V4L2: MIPI CSI-2 전송
    GST->>V4L2: VIDIOC_DQBUF 호출
    V4L2-->>GST: 버퍼 반환 + PTS 33ms
    GST->>Tee: 버퍼 + PTS 전달
    Tee->>QueuePTS: 버퍼 + PTS 전달
    Tee->>QueueIMG: 버퍼 + PTS 전달
    QueuePTS->>AppPTS: 버퍼 + PTS 전달
    QueueIMG->>AppIMG: 버퍼 + PTS 전달
    AppPTS->>CppPTS: on_new_pts 콜백
    AppIMG->>CppIMG: on_new_image 콜백
```

### 2.2 동기화 기준 설정

```mermaid
sequenceDiagram
    participant CAM0 as CAM0 파이프라인
    participant CAM1 as CAM1 파이프라인
    participant CAMN as CAMN 파이프라인
    participant Main as 메인 쓰레드
    participant Sync as 동기화 로직
    
    Note over CAM0,Sync: 첫 프레임 수신
    CAM0->>Main: first_pts = 1000.50ms
    CAM1->>Main: first_pts = 1000.83ms
    CAMN->>Main: first_pts = 1001.12ms
    
    Main->>Sync: 모든 카메라 첫 프레임 수신 확인
    Sync->>Sync: sync_base_pts = maxfirst_frame_pts<br/>= 1001.12ms
    
    Sync->>CAM0: setSyncBasePTS1001.12ms
    Sync->>CAM1: setSyncBasePTS1001.12ms
    Sync->>CAMN: setSyncBasePTS1001.12ms
    
    Note over CAM0,Sync: 이후 프레임 처리
    CAM0->>Sync: pts_offset = pts - sync_base_pts
    CAM1->>Sync: pts_offset = pts - sync_base_pts
    CAMN->>Sync: pts_offset = pts - sync_base_pts
    
    Sync->>Sync: 동기화 차이 계산<br/>diff = absmax_pts - min_pts
```

---

## 3. 버퍼 및 큐 구조

### 3.1 버퍼 계층 구조

```mermaid
graph TD
    subgraph "계층 1: V4L2 드라이버 버퍼 커널 공간"
        V4L_BUF0[버퍼 0<br/>MMAP<br/>~5MB]
        V4L_BUF1[버퍼 1<br/>MMAP<br/>~5MB]
        V4L_BUF2[버퍼 2<br/>MMAP<br/>~5MB]
        
        V4L_BUF0 -->|VIDIOC_QBUF| V4L_BUF1
        V4L_BUF1 -->|VIDIOC_QBUF| V4L_BUF2
        V4L_BUF2 -->|VIDIOC_QBUF| V4L_BUF0
    end
    
    subgraph "계층 2: GStreamer v4l2src"
        GST_BUF[GStreamer 버퍼<br/>2-3개<br/>PTS 포함]
        V4L_BUF0 -->|VIDIOC_DQBUF| GST_BUF
        V4L_BUF1 -->|VIDIOC_DQBUF| GST_BUF
        V4L_BUF2 -->|VIDIOC_DQBUF| GST_BUF
    end
    
    subgraph "계층 3: GStreamer nvvidconv"
        NVVID_BUF[nvvidconv 버퍼<br/>I420 포맷 변환]
        GST_BUF --> NVVID_BUF
    end
    
    subgraph "계층 4: GStreamer tee 분기"
        TEE_BUF[tee 분기<br/>두 개의 브랜치]
        NVVID_BUF --> TEE_BUF
    end
    
    subgraph "계층 5: GStreamer queue PTS 브랜치"
        QUEUE_PTS_BUF[queue 요소<br/>max-size-buffers=100<br/>지터 흡수]
        TEE_BUF -->|PTS 수집| QUEUE_PTS_BUF
    end
    
    subgraph "계층 6: GStreamer queue Image 브랜치"
        QUEUE_IMG_BUF[queue 요소<br/>max-size-buffers=30<br/>이미지 저장용]
        TEE_BUF -->|이미지 저장| QUEUE_IMG_BUF
    end
    
    subgraph "계층 7: appsink sink_pts 버퍼"
        APP_PTS_BUF0[appsink sink_pts<br/>max-buffers=1]
        QUEUE_PTS_BUF --> APP_PTS_BUF0
    end
    
    subgraph "계층 8: appsink sink_image 버퍼"
        APP_IMG_BUF0[appsink sink_image<br/>max-buffers=5]
        QUEUE_IMG_BUF --> NVJPG_BUF[nvjpegenc<br/>JPEG 인코딩]
        NVJPG_BUF --> APP_IMG_BUF0
    end
    
    subgraph "계층 9: C++ 콜백 처리"
        CPP_PTS[C++ on_new_pts<br/>CSV 기록]
        CPP_IMG[C++ on_new_image<br/>JPEG 저장]
        APP_PTS_BUF0 -->|콜백| CPP_PTS
        APP_IMG_BUF0 -->|콜백| CPP_IMG
    end
    
    style V4L_BUF0 fill:#ffe1f5
    style V4L_BUF1 fill:#ffe1f5
    style V4L_BUF2 fill:#ffe1f5
    style GST_BUF fill:#e1ffe1
    style NVVID_BUF fill:#e1ffe1
    style TEE_BUF fill:#e1ffe1
    style QUEUE_PTS_BUF fill:#e1ffe1
    style QUEUE_IMG_BUF fill:#e1ffe1
    style APP_PTS_BUF0 fill:#e1ffe1
    style APP_IMG_BUF0 fill:#e1ffe1
    style CPP_PTS fill:#f5e1ff
    style CPP_IMG fill:#f5e1ff
```

### 3.2 버퍼 순환 및 큐 관리

```mermaid
stateDiagram-v2
    [*] --> V4L2_버퍼_할당: VIDIOC_REQBUFS
    V4L2_버퍼_할당 --> V4L2_버퍼_사용가능: VIDIOC_QBUF
    
    V4L2_버퍼_사용가능 --> V4L2_버퍼_사용중: 프레임 도착
    V4L2_버퍼_사용중 --> GStreamer_처리: VIDIOC_DQBUF 호출
    GStreamer_처리 --> GStreamer_nvvidconv: I420 변환
    GStreamer_nvvidconv --> GStreamer_tee: tee 분기
    
    GStreamer_tee --> GStreamer_큐_PTS: PTS 수집 브랜치
    GStreamer_tee --> GStreamer_큐_IMG: 이미지 저장 브랜치
    
    GStreamer_큐_PTS --> appsink_버퍼_PTS: 버퍼링
    GStreamer_큐_IMG --> nvjpegenc: JPEG 인코딩
    nvjpegenc --> appsink_버퍼_IMG: 버퍼링
    
    appsink_버퍼_PTS --> Cpp_콜백_PTS: on_new_pts
    appsink_버퍼_IMG --> Cpp_콜백_IMG: on_new_image
    
    Cpp_콜백_PTS --> CSV_저장: CSV 파일 기록
    Cpp_콜백_IMG --> JPEG_저장: JPEG 파일 저장
    
    CSV_저장 --> [*]
    JPEG_저장 --> [*]
    
    GStreamer_처리 --> V4L2_버퍼_사용가능: VIDIOC_QBUF 재등록
```

---

## 4. 이미지 저장 및 검증 프로세스

### 4.1 C++ 콜백 처리 흐름

```mermaid
sequenceDiagram
    participant GST as GStreamer
    participant AppPTS as appsink sink_pts
    participant AppIMG as appsink sink_image
    participant CppPTS as C++ on_new_pts
    participant CppIMG as C++ on_new_image
    participant CSV as CSV 파일
    participant Disk as 디스크
    
    GST->>AppPTS: 버퍼 + PTS 전달
    GST->>AppIMG: 버퍼 + PTS 전달
    
    AppPTS->>CppPTS: on_new_pts 콜백 호출
    CppPTS->>CppPTS: PTS 추출<br/>pts_ms = buffer.pts / 1000000.0
    CppPTS->>CppPTS: sync_base_pts 확인
    CppPTS->>CppPTS: csv_frame_counter 증가
    CppPTS->>CppPTS: max_frame_number 체크
    CppPTS->>CppPTS: relative_pts 계산
    CppPTS->>CSV: CSV 파일 기록<br/>Frame,PTS_ms
    
    AppIMG->>CppIMG: on_new_image 콜백 호출
    CppIMG->>CppIMG: PTS 추출<br/>pts_ms = buffer.pts / 1000000.0
    CppIMG->>CppIMG: sync_base_pts 확인
    CppIMG->>CppIMG: image_frame_counter 증가
    CppIMG->>CppIMG: max_frame_number 체크
    CppIMG->>CppIMG: JPEG 버퍼 추출
    CppIMG->>CppIMG: 파일명 생성<br/>0001_0000.00ms.jpg
    CppIMG->>Disk: JPEG 파일 저장
```

### 4.2 프레임 동기화 검증 프로세스

```mermaid
flowchart TD
    START[프레임 수집 시작] --> FIRST[첫 프레임 수신]
    
    FIRST --> COLLECT[각 카메라 첫 프레임 PTS 수집<br/>on_new_pts 콜백]
    COLLECT --> SYNC{모든 카메라<br/>첫 프레임 수신?}
    
    SYNC -->|No| WAIT[대기]
    WAIT --> COLLECT
    
    SYNC -->|Yes| BASE[동기화 기준 설정<br/>sync_base_pts = maxfirst_frame_pts]
    
    BASE --> SET[모든 카메라에<br/>setSyncBasePTS 호출]
    
    SET --> CAPTURE[프레임 캡처 루프]
    
    CAPTURE --> PTS[on_new_pts 콜백<br/>PTS 수집 및 CSV 기록]
    CAPTURE --> IMG[on_new_image 콜백<br/>이미지 저장]
    
    PTS --> CHECK_MAX{max_frame_number<br/>체크}
    IMG --> CHECK_MAX
    
    CHECK_MAX -->|초과| SKIP[프레임 스킵]
    CHECK_MAX -->|정상| SAVE[프레임 저장]
    
    SAVE --> DIFF[PTS 차이 계산<br/>diff = abscam0_pts - cam1_pts]
    DIFF --> STATS[통계 계산<br/>평균 최대 표준편차]
    STATS --> CSV_FILE[CSV 파일 저장]
    
    CSV_FILE --> END{캡처 시간<br/>종료?}
    END -->|No| CAPTURE
    END -->|Yes| FINISH[완료]
    
    SKIP --> END
    
    style START fill:#e1f5ff
    style BASE fill:#fff4e1
    style SAVE fill:#e1ffe1
    style STATS fill:#e1ffe1
    style FINISH fill:#e1f5ff
```

---

## 5. 핵심 사항 요약

### 5.1 PTS 설정 및 전달 요약

| 단계 | 위치 | PTS 설정 방식 | 특징 |
|------|------|--------------|------|
| **1. 하드웨어** | CMOS 센서 | 하드웨어 타임스탬프 | 센서 캡처 시점 |
| **2. V4L2 드라이버** | 커널 공간 | `struct timeval` | `VIDIOC_DQBUF` 호출 시 설정 |
| **3. GStreamer** | v4l2src | `do-timestamp=true` | V4L2 타임스탬프를 PTS로 사용 |
| **4. tee 분기** | GStreamer | PTS 전달 | 두 개의 브랜치로 분기 |
| **5. C++** | appsink 콜백 | `buffer.pts` | 나노초 → 밀리초 변환 |

### 5.2 버퍼 및 큐 구조 요약

| 계층 | 위치 | 크기 | 역할 | 특징 |
|-----|------|------|------|------|
| **V4L2 버퍼** | 커널 공간 | 3-4개/채널 | 하드웨어 프레임 저장 | MMAP, VIDIOC_DQBUF로 순환 |
| **GStreamer queue PTS** | 파이프라인 | 100개 | 지터 흡수 | PTS 수집용 버퍼링 |
| **GStreamer queue Image** | 파이프라인 | 30개 | 이미지 저장용 버퍼링 | 하드웨어 인코딩 전 버퍼링 |
| **appsink sink_pts** | GStreamer | 1개/채널 | PTS 수집 전 버퍼링 | `drop=true` 시 블로킹 없음 |
| **appsink sink_image** | GStreamer | 5개/채널 | 이미지 저장 전 버퍼링 | `drop=true` 시 블로킹 없음 |

### 5.3 이미지 저장 프로세스 요약

```mermaid
graph LR
    A[GStreamer<br/>appsink sink_image] -->|on_new_image| B[C++ 콜백]
    B -->|PTS 추출| C[동기화 기준 확인]
    C -->|sync_base 이후| D[프레임 번호 계산]
    D -->|max_frame_number 체크| E[JPEG 버퍼 추출]
    E -->|파일명 생성| F[0001_0000.00ms.jpg]
    F -->|디스크 저장| G[JPEG 파일]
    
    style A fill:#e1ffe1
    style B fill:#f5e1ff
    style E fill:#fff4e1
    style F fill:#fff4e1
    style G fill:#ffe1e1
```

### 5.4 주요 설정값

#### GStreamer 파이프라인 설정

```cpp
// 이미지 저장 활성화 시
"v4l2src device=/dev/video0 do-timestamp=true ! "
"video/x-raw ! "
"nvvidconv ! video/x-raw,format=I420 ! "
"tee name=t "
"t. ! queue max-size-buffers=30 max-size-time=0 max-size-bytes=0 leaky=downstream ! "
"nvjpegenc quality=70 ! "
"appsink name=sink_image emit-signals=true max-buffers=5 drop=true sync=false "
"t. ! queue max-size-buffers=100 max-size-time=0 max-size-bytes=0 leaky=downstream ! "
"appsink name=sink_pts emit-signals=true max-buffers=1 drop=true sync=false"
```

#### CameraManager 클래스 주요 메서드

```cpp
class CameraManager {
    // PTS 수집 콜백
    static GstFlowReturn on_new_pts(GstElement* sink, gpointer user_data);
    
    // 이미지 저장 콜백
    static GstFlowReturn on_new_image(GstElement* sink, gpointer user_data);
    
    // 동기화 기준 설정
    void setSyncBasePTS(double sync_base);
    
    // 프레임 번호 제한 설정
    void setMaxFrameNumber(int max_frame);
    
    // PTS 조회
    double getSyncBasePTS() const;
    double getFirstPTS() const;
    double getLastPTS() const;
    
    // 프레임 카운트 조회
    int getFrameCount() const;
};
```

### 5.5 성능 최적화 포인트

1. **V4L2 버퍼 크기**: 기본 3-4개 (드라이버 설정)
2. **GStreamer queue PTS**: 100개 버퍼로 지터 흡수
3. **GStreamer queue Image**: 30개 버퍼로 하드웨어 인코딩 전 버퍼링
4. **appsink sink_pts max-buffers**: 1개 (PTS 수집 최소화)
5. **appsink sink_image max-buffers**: 5개 (이미지 저장 안정성)
6. **하드웨어 가속**: nvvidconv + nvjpegenc (I/O 블로킹 최소화)
7. **JPEG quality**: 70 (저장 속도와 품질 균형)

### 5.6 문제 발생 시나리오 (33ms → 50ms → 20ms)

```mermaid
sequenceDiagram
    participant V4L2 as V4L2 드라이버
    participant GST as GStreamer
    participant CppPTS as C++ on_new_pts
    participant CppIMG as C++ on_new_image
    
    Note over V4L2,CppIMG: 정상 케이스 33ms 간격
    V4L2->>GST: Frame N T=0ms
    GST->>CppPTS: on_new_pts 콜백
    GST->>CppIMG: on_new_image 콜백
    CppPTS->>CppPTS: CSV 기록 2ms
    CppIMG->>CppIMG: JPEG 저장 2ms
    CppPTS-->>GST: 완료
    CppIMG-->>GST: 완료
    
    V4L2->>GST: Frame N+1 T=33ms
    GST->>CppPTS: on_new_pts 콜백
    GST->>CppIMG: on_new_image 콜백
    
    Note over CppIMG: 블로킹 발생
    CppPTS->>CppPTS: CSV 기록 시작
    CppIMG->>CppIMG: JPEG 저장 시작
    Note over CppIMG: 디스크 I/O 지연
    CppIMG->>CppIMG: JPEG 저장 지연 17ms
    CppPTS-->>GST: 완료 T=35ms
    CppIMG-->>GST: 완료 T=50ms
    
    Note over V4L2,CppIMG: 결과: 33ms → 50ms 간격
    V4L2->>GST: Frame N+2 T=66ms
    GST->>CppPTS: on_new_pts 콜백
    GST->>CppIMG: on_new_image 콜백
    CppPTS->>CppPTS: 정상 처리 2ms
    CppIMG->>CppIMG: 정상 처리 2ms
    CppPTS-->>GST: 완료 T=68ms
    CppIMG-->>GST: 완료 T=68ms
    
    Note over V4L2,CppIMG: 보상: 50ms → 18ms 간격 20ms로 보임
```

---

## 6. 검증 및 분석

### 6.1 CSV 파일 구조

#### cam0_pts.csv
```csv
Frame,PTS_ms
1,0.00
2,33.33
3,66.66
4,100.00
...
```

**파일명 형식**: `cam{id}_pts.csv` (예: `cam0_pts.csv`, `cam1_pts.csv`)

**데이터 형식**:
- `Frame`: 프레임 번호 (1부터 시작)
- `PTS_ms`: 상대 PTS (밀리초, 첫 프레임 = 0.00ms)

### 6.2 이미지 파일 구조

**파일명 형식**: `{frame_number:04d}_{relative_pts:07.2f}ms.jpg`

**예시**:
- `0001_0000.00ms.jpg` (첫 프레임, 0.00ms)
- `0002_0033.33ms.jpg` (두 번째 프레임, 33.33ms)
- `0003_0066.66ms.jpg` (세 번째 프레임, 66.66ms)

**저장 위치**: `Images/YYYYMMDD_HHMMSS/cam{id}/`

### 6.3 통계 분석 항목

- **평균 PTS 차이**: 카메라 간 평균 동기화 오차
- **최대 차이**: 최대 동기화 오차
- **표준편차**: 동기화 안정성 지표
- **10ms 초과 분석**: 프레임 간격 변동성
- **첫 프레임 동기화**: 동기화 기준 정확도
- **프레임 수 정확도**: 목표 시간 대비 저장된 프레임 수

### 6.4 프레임 동기화 검증 리포트

```
========================================
Frame Sync 통계 분석
========================================

## 상세 Timestamp 로그 (처음 33개 프레임, 약 1초):
Frame CAM0 CAM1 CAM2 CAM3 CAM4 CAM5 최대차이
    1    0.00     0.00     0.00    0.00    0.00    0.00    0.00
    2   33.33    33.33    33.33   33.33   33.33   33.33    0.00
    3   66.66    66.66    66.66   66.66   66.66   66.66    0.00
    ...

📊 Frame Sync 통계:
   평균 PTS 차이: 0.25ms
   최대 차이: 4.94ms
   최소 차이: 0.00ms
   표준편차: 0.96ms
   실제 프레임 수: CAM0=30개, CAM1=30개, CAM2=30개, CAM3=30개, CAM4=30개, CAM5=30개
   총 프레임 수: 180개 (각 카메라별 합계)

🎯 33ms 기준 ±10ms 범위 벗어남 분석:
   33ms 기준 ±10ms 범위 벗어남: 0개 / 174개 (프레임 간격 개수)
   비율: 0.00%
```

---

## 7. 결론

이 시스템은 GMSL2 하드웨어의 완벽한 동기화를 활용하여, V4L2 드라이버의 하드웨어 타임스탬프를 PTS로 사용하고, GStreamer 파이프라인을 통해 C++ 애플리케이션으로 전달합니다. `tee`로 파이프라인을 분기하여 PTS 수집과 이미지 저장을 독립적으로 처리하며, 하드웨어 가속 인코딩을 통해 I/O 블로킹을 최소화합니다. `max_frame_number` 기반 프레임 제한으로 정확한 프레임 수를 저장하고, PTS 기반 동기화 분석을 통해 멀티 카메라 시스템의 성능을 검증합니다.

### 핵심 특징

1. ✅ **하드웨어 동기화**: GMSL2 + MAX9296의 완벽한 동기화
2. ✅ **정확한 PTS**: V4L2 하드웨어 타임스탬프 사용 (`do-timestamp=true`)
3. ✅ **파이프라인 분기**: tee로 PTS 수집과 이미지 저장 분리
4. ✅ **하드웨어 가속**: nvvidconv + nvjpegenc로 I/O 블로킹 최소화
5. ✅ **정확한 프레임 수**: max_frame_number 기반 제한
6. ✅ **검증 가능**: PTS 기반 동기화 분석 및 CSV 저장

---

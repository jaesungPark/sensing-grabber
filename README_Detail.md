# Sensing-grabber CCG3-8H 카메라 시스템 - 상세 가이드

CCG3-8H GMSL 비디오 캡처 카드와 연동하여 8개 카메라를 제어하는 시스템입니다.

## 📋 목차

1. [빠른 시작](#-빠른-시작)
2. [시스템 요구사항](#-시스템-요구사항)
3. [초기 설정](#-초기-설정)
4. [실행 방법](#-실행-방법)
5. [문제 해결](#-문제-해결)
6. [주요 변경사항](#-주요-변경사항)
7. [프로젝트 구조](#-프로젝트-구조)
8. [참고 문서](#-참고-문서)

---

## 🚀 빠른 시작

### 5분 안에 시작하기

#### 1단계: 필수 패키지 설치
```bash
sudo apt update
sudo apt install -y guvcview python3-opencv
```

#### 2단계: 실행 권한 부여
```bash
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver

# 스크립트 권한
chmod +x bash/*.sh

# Tools 권한
chmod +x tools/* tools/pcie_a53_rw/* tools/pcie_reg_rw/* tools/xdma_v4l2_rw/*
```

#### 3단계: Desktop 파일 설정
```bash
# 실행 권한 및 신뢰 설정
chmod +x /home/nx/Desktop/*.desktop
gio set /home/nx/Desktop/CCG3-8H-All-Cameras.desktop metadata::trusted true
gio set /home/nx/Desktop/CCG3-8H-guvcview-demo.desktop metadata::trusted true
```

#### 4단계: 실행
- **Desktop 아이콘 더블클릭** 또는
- **터미널에서**:
  ```bash
  /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash/start_view_all_cameras.sh
  ```

### 필수 체크리스트

| 항목 | 명령어 | 확인 |
|------|--------|------|
| guvcview 설치 | `which guvcview` | ✅ |
| OpenCV 설치 | `python3 -c "import cv2"` | ✅ |
| 스크립트 권한 | `ls -l bash/*.sh \| grep -v "^-rwx"` | ✅ |
| Tools 권한 | `ls -l tools/serdes_cfg tools/reg_rw tools/video_rw` | ✅ |

---

## ⚙️ 시스템 요구사항

- **OS**: Ubuntu 18.04 / 20.04 / 22.04
- **필수 패키지**: 
  - `guvcview` - 카메라 뷰어 (8개 카메라 동시 표시용)
  - `python3-opencv` - Python 기반 카메라 스크립트용
- **하드웨어**: CCG3-8H PCIe 카드

### 필수 패키지 설치
```bash
sudo apt update
sudo apt install -y guvcview python3-opencv
```

---

## 🔧 초기 설정

### 1. 프로젝트 디렉토리 구조
```
/home/nx/works/sensing-grabber/
└── CoaxCapture-CCG3-main/
    └── Driver/
        ├── bash/          # 실행 스크립트
        └── tools/          # 하드웨어 제어 도구
```

### 2. 실행 권한 부여

#### 스크립트 파일 권한 설정
```bash
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash
chmod +x *.sh
```

#### Tools 디렉토리 실행 파일 권한 설정
```bash
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver
chmod +x tools/* tools/pcie_a53_rw/* tools/pcie_reg_rw/* tools/xdma_v4l2_rw/*
```

**중요**: `serdes_cfg`, `reg_rw`, `video_rw` 등의 실행 파일에 실행 권한이 없으면 카드 초기화가 실패합니다.

### 3. Desktop 파일 설정

#### Desktop 파일 위치
- `/home/nx/Desktop/CCG3-8H-All-Cameras.desktop`
- `/home/nx/Desktop/CCG3-8H-guvcview-demo.desktop`

#### Desktop 파일 설정 내용
```ini
[Desktop Entry]
Version=1.0
Type=Application
Name=CCG3-8H All Cameras Demo
Comment=CCG3-8H 모든 카메라 영상 동시 표시 (video0~video7)
Exec=gnome-terminal -- bash -c "/home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash/start_view_all_cameras.sh; exec bash"
Icon=camera-web
Terminal=true
Categories=Video;AudioVideo;
StartupNotify=true
MimeType=application/x-desktop;
```

#### Desktop 파일 등록
```bash
# 실행 권한 부여
chmod +x /home/nx/Desktop/*.desktop

# 신뢰 설정
gio set /home/nx/Desktop/CCG3-8H-All-Cameras.desktop metadata::trusted true
gio set /home/nx/Desktop/CCG3-8H-guvcview-demo.desktop metadata::trusted true

# Applications 디렉토리에 등록 (선택사항)
desktop-file-install --dir=/home/nx/.local/share/applications \
    /home/nx/Desktop/CCG3-8H-All-Cameras.desktop \
    /home/nx/Desktop/CCG3-8H-guvcview-demo.desktop
```

---

## 🎯 실행 방법

### 방법 1: Desktop 아이콘 더블클릭
- `CCG3-8H-All-Cameras.desktop`: Python 스크립트로 모든 카메라를 한 화면에 표시
- `CCG3-8H-guvcview-demo.desktop`: guvcview로 8개 카메라 창을 각각 표시

### 방법 2: 터미널에서 직접 실행
```bash
# 모든 카메라 한 화면에 표시
/home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash/start_view_all_cameras.sh

# guvcview로 각 카메라 창 표시
/home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash/start_guvcview.sh
```

### 방법 3: gtk-launch 사용 (등록된 경우)
```bash
gtk-launch CCG3-8H-All-Cameras
gtk-launch CCG3-8H-guvcview-demo
```

### 실행 순서
스크립트는 자동으로 다음 순서로 실행됩니다:
1. 드라이버 로드 (`sudo ./load_modules.sh`)
2. 카드 초기화 (`sudo ./pcie_init_card0.sh`)
3. 카메라 영상 표시

**주의**: 드라이버 로드 및 카드 초기화 시 sudo 비밀번호 입력이 필요합니다.

### 주요 기능

#### 1. 모든 카메라 한 화면에 표시
- Python + OpenCV 기반
- 8개 카메라를 2x4 그리드로 표시
- 실행: `start_view_all_cameras.sh`

#### 2. 각 카메라 개별 창 표시
- guvcview 기반
- 8개 카메라를 각각 별도 창으로 표시
- 실행: `start_guvcview.sh`

---

## 🔧 문제 해결

### 1. "Permission denied" 오류

**증상**: `./common_fun.sh: line XX: ../tools/serdes_cfg: Permission denied`

**해결**:
```bash
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver
chmod +x tools/* tools/pcie_a53_rw/* tools/pcie_reg_rw/* tools/xdma_v4l2_rw/*
```

### 2. "guvcview: command not found" 오류

**해결**:
```bash
sudo apt install -y guvcview
```

### 3. "ModuleNotFoundError: No module named 'cv2'" 오류

**해결**:
```bash
sudo apt install -y python3-opencv
```

### 4. "command not found" 오류 (sudo 실행 시)

**원인**: sudo 실행 시 작업 디렉토리가 변경됨

**해결**: 스크립트에서 절대 경로 사용 (이미 적용됨)
```bash
sudo "$SCRIPT_DIR/load_modules.sh"  # ✅ 올바른 방법
sudo ./load_modules.sh              # ❌ 잘못된 방법
```

### 5. Desktop 파일이 실행되지 않음

**해결**:
```bash
# 실행 권한 부여
chmod +x /home/nx/Desktop/*.desktop

# 신뢰 설정
gio set /home/nx/Desktop/CCG3-8H-All-Cameras.desktop metadata::trusted true
gio set /home/nx/Desktop/CCG3-8H-guvcview-demo.desktop metadata::trusted true

# 또는 파일 속성에서 "실행 파일로 실행 허용" 체크
```

### 6. 재부팅 후 카메라가 동작하지 않음

**해결**: 재부팅 후 다음 순서로 실행
1. 드라이버 로드: `sudo ./load_modules.sh`
2. 카드 초기화: `sudo ./pcie_init_card0.sh`
3. 카메라 테스트

---

## 📝 주요 변경사항

### 2024-12-15 - 서버 배포 준비 및 경로 수정

#### 1. 경로 자동 감지 방식 적용
**파일**: `start_view_all_cameras.sh`, `start_guvcview.sh`

**변경 내용**:
- 하드코딩된 경로 `/home/katech/works/sensing-grabber/...` 제거
- 스크립트 위치 자동 감지 방식으로 변경
- 어느 위치에서 실행해도 정상 동작

**변경 전**:
```bash
cd /home/katech/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash
```

**변경 후**:
```bash
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"
```

#### 2. Sudo 실행 시 절대 경로 사용
**파일**: `start_view_all_cameras.sh`, `start_guvcview.sh`

**변경 내용**:
- sudo 실행 시 작업 디렉토리 문제 해결
- 상대 경로 대신 절대 경로 사용

**변경 전**:
```bash
sudo ./load_modules.sh
sudo ./pcie_init_card0.sh
```

**변경 후**:
```bash
sudo "$SCRIPT_DIR/load_modules.sh"
sudo "$SCRIPT_DIR/pcie_init_card0.sh"
```

#### 3. 필수 패키지 설치 확인 로직 추가
**파일**: `start_view_all_cameras.sh`, `start_guvcview.sh`

**변경 내용**:
- 실행 전 필수 패키지 설치 여부 확인
- 미설치 시 명확한 안내 메시지 표시

**추가된 확인 항목**:
- `start_guvcview.sh`: `guvcview` 패키지 확인
- `start_view_all_cameras.sh`: `python3-opencv` (cv2) 모듈 확인

#### 4. 실행 권한 설정
**대상 파일**:
- `Driver/bash/*.sh` - 모든 스크립트 파일
- `Driver/tools/*` - 하드웨어 제어 도구
- `Driver/tools/pcie_a53_rw/*`
- `Driver/tools/pcie_reg_rw/*`
- `Driver/tools/xdma_v4l2_rw/*`

**명령어**:
```bash
chmod +x Driver/bash/*.sh
chmod +x Driver/tools/* Driver/tools/pcie_a53_rw/* Driver/tools/pcie_reg_rw/* Driver/tools/xdma_v4l2_rw/*
```

**중요**: 실행 권한이 없으면 `Permission denied` 오류 발생

#### 5. Desktop 파일 설정
**파일**: 
- `/home/nx/Desktop/CCG3-8H-All-Cameras.desktop`
- `/home/nx/Desktop/CCG3-8H-guvcview-demo.desktop`

**변경 내용**:
- `Exec` 줄을 `gnome-terminal` 명시적 사용으로 변경
- 실행 권한 및 신뢰 설정 적용
- Applications 디렉토리에 등록

**변경 전**:
```ini
Exec=/home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash/start_view_all_cameras.sh
```

**변경 후**:
```ini
Exec=gnome-terminal -- bash -c "/home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash/start_view_all_cameras.sh; exec bash"
```

### 해결된 문제

1. ✅ **경로 문제**: 하드코딩된 경로로 인한 실행 실패 → 자동 감지 방식으로 해결
2. ✅ **Permission denied**: 실행 권한 부족 → 모든 실행 파일에 권한 부여
3. ✅ **Sudo 경로 문제**: sudo 실행 시 상대 경로 실패 → 절대 경로 사용
4. ✅ **패키지 미설치**: 실행 시 오류 발생 → 사전 확인 로직 추가
5. ✅ **Desktop 실행 실패**: 더블클릭 시 실행 안 됨 → 터미널 명시적 사용 및 신뢰 설정

### 새 서버 배포 시 체크리스트

- [ ] 필수 패키지 설치: `sudo apt install -y guvcview python3-opencv`
- [ ] 스크립트 실행 권한: `chmod +x Driver/bash/*.sh`
- [ ] Tools 실행 권한: `chmod +x Driver/tools/*` (하위 디렉토리 포함)
- [ ] Desktop 파일 설정 및 신뢰 설정
- [ ] 경로 확인: 하드코딩된 경로가 없는지 확인

---

## 📁 프로젝트 구조

```
sensing-grabber/
├── README.md                    # 요약 문서
├── README_Detail.md             # 이 파일 (상세 가이드)
├── SETUP_GUIDE.md               # 설정 가이드
├── CoaxCapture-CCG3-main/
│   ├── Driver/
│   │   ├── bash/               # 실행 스크립트
│   │   │   ├── start_view_all_cameras.sh
│   │   │   ├── start_guvcview.sh
│   │   │   ├── SETUP_SUMMARY.md
│   │   │   └── TROUBLESHOOTING.md
│   │   └── tools/              # 하드웨어 제어 도구
│   └── FirmwareResources/      # 펌웨어 파일
└── CCG3-8H-All-Cameras.desktop
└── CCG3-8H-guvcview-demo.desktop
```

---

## 📚 참고 문서

### 원본 문서
- **[원본 README](CoaxCapture-CCG3-main/readme.md)** - 하드웨어 및 펌웨어 정보
- **[설정 요약](CoaxCapture-CCG3-main/Driver/bash/SETUP_SUMMARY.md)** - 카드 설정 정보
- **[문제 해결](CoaxCapture-CCG3-main/Driver/bash/TROUBLESHOOTING.md)** - 추가 문제 해결 방법
- **[사용자 매뉴얼](CoaxCapture-CCG3-main/Document/【CoaxCapture】 GMSL Video Capture Card_User Maunal_V1.2_EN.pdf)** - 공식 사용자 매뉴얼

---

## 📞 지원

문제가 발생하면 다음 순서로 확인하세요:
1. [README.md](README.md) - 요약 및 빠른 참조
2. [SETUP_GUIDE.md](SETUP_GUIDE.md) - 설정 가이드
3. 이 문서의 [문제 해결](#-문제-해결) 섹션 - 일반적인 문제
4. [원본 문제 해결 문서](CoaxCapture-CCG3-main/Driver/bash/TROUBLESHOOTING.md) - 추가 문제 해결

---

**버전**: 1.0  
**최종 업데이트**: 2024-12-15


# CCG3-8H 카메라 시스템 설정 가이드

이 문서는 CCG3-8H 카메라 시스템을 새 서버에 설정하고 실행하기 위한 핵심 가이드입니다.

## 📋 목차
1. [시스템 요구사항](#시스템-요구사항)
2. [초기 설정](#초기-설정)
3. [주요 변경사항](#주요-변경사항)
4. [실행 방법](#실행-방법)
5. [문제 해결](#문제-해결)

---

## 시스템 요구사항

### 필수 패키지 설치
```bash
sudo apt update
sudo apt install -y guvcview python3-opencv
```

- **guvcview**: 카메라 영상 뷰어 (8개 카메라 동시 표시용)
- **python3-opencv**: Python 기반 카메라 스크립트용

---

## 초기 설정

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

---

## 주요 변경사항

### 1. 경로 자동 감지 방식 적용

**변경 전**: 하드코딩된 경로 사용
```bash
cd /home/katech/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash
```

**변경 후**: 스크립트 위치 자동 감지
```bash
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"
```

**적용 파일**:
- `start_view_all_cameras.sh`
- `start_guvcview.sh`

### 2. Sudo 실행 시 절대 경로 사용

**변경 전**: 상대 경로 사용 (sudo 실행 시 경로 문제 발생)
```bash
sudo ./load_modules.sh
sudo ./pcie_init_card0.sh
```

**변경 후**: 절대 경로 사용
```bash
sudo "$SCRIPT_DIR/load_modules.sh"
sudo "$SCRIPT_DIR/pcie_init_card0.sh"
```

### 3. 필수 패키지 설치 확인 로직 추가

#### start_guvcview.sh
```bash
# guvcview 설치 확인
if ! command -v guvcview &> /dev/null; then
    echo "오류: guvcview가 설치되어 있지 않습니다."
    echo "다음 명령으로 설치하세요:"
    echo "  sudo apt update"
    echo "  sudo apt install -y guvcview"
    exit 1
fi
```

#### start_view_all_cameras.sh
```bash
# OpenCV 설치 확인
if ! python3 -c "import cv2" 2>/dev/null; then
    echo "오류: OpenCV (cv2)가 설치되어 있지 않습니다."
    echo "다음 명령으로 설치하세요:"
    echo "  sudo apt update"
    echo "  sudo apt install -y python3-opencv"
    exit 1
fi
```

### 4. Desktop 파일 설정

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

## 실행 방법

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

---

## 문제 해결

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

## 핵심 체크리스트

새 서버에 설정할 때 다음 사항을 확인하세요:

- [ ] 필수 패키지 설치: `guvcview`, `python3-opencv`
- [ ] 스크립트 파일 실행 권한: `chmod +x Driver/bash/*.sh`
- [ ] Tools 실행 파일 권한: `chmod +x Driver/tools/*`
- [ ] Desktop 파일 실행 권한 및 신뢰 설정
- [ ] 스크립트 경로가 올바른지 확인 (하드코딩된 경로 제거 확인)
- [ ] sudo 실행 시 절대 경로 사용 확인

---

## 참고 파일

- **설정 요약**: `CoaxCapture-CCG3-main/Driver/bash/SETUP_SUMMARY.md`
- **문제 해결**: `CoaxCapture-CCG3-main/Driver/bash/TROUBLESHOOTING.md`
- **실행 스크립트**: 
  - `start_view_all_cameras.sh` - Python 기반 모든 카메라 표시
  - `start_guvcview.sh` - guvcview 기반 카메라 표시

---


# 빠른 시작 가이드 (Quick Start)

### 1단계: 필수 패키지 설치
```bash
sudo apt update
sudo apt install -y guvcview python3-opencv
```

### 2단계: 실행 권한 부여
```bash
cd /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver

# 스크립트 권한
chmod +x bash/*.sh

# Tools 권한
chmod +x tools/* tools/pcie_a53_rw/* tools/pcie_reg_rw/* tools/xdma_v4l2_rw/*
```

### 3단계: Desktop 파일 설정
```bash
# 실행 권한 및 신뢰 설정
chmod +x /home/nx/Desktop/*.desktop
gio set /home/nx/Desktop/CCG3-8H-All-Cameras.desktop metadata::trusted true
gio set /home/nx/Desktop/CCG3-8H-guvcview-demo.desktop metadata::trusted true
```

### 4단계: 실행
- **Desktop 아이콘 더블클릭** 또는
- **터미널에서**:
  ```bash
  /home/nx/works/sensing-grabber/CoaxCapture-CCG3-main/Driver/bash/start_view_all_cameras.sh
  ```

---

## 📋 필수 체크리스트

| 항목 | 명령어 | 확인 |
|------|--------|------|
| guvcview 설치 | `which guvcview` | ✅ |
| OpenCV 설치 | `python3 -c "import cv2"` | ✅ |
| 스크립트 권한 | `ls -l bash/*.sh \| grep -v "^-rwx"` | ✅ |
| Tools 권한 | `ls -l tools/serdes_cfg tools/reg_rw tools/video_rw` | ✅ |

---

## 🔧 문제 해결 (1분)

### "Permission denied" 오류
```bash
chmod +x Driver/tools/* Driver/tools/*/*
```

### "guvcview: command not found"
```bash
sudo apt install -y guvcview
```

### "ModuleNotFoundError: No module named 'cv2'"
```bash
sudo apt install -y python3-opencv
```

---

## 📚 더 자세한 정보

- **상세 가이드**: `SETUP_GUIDE.md`


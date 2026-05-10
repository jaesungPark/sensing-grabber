# systemd — 라이다용 `ptp4l` / `phc2sys` 설치 가이드

## 전제

- `ptp4l`·`phc2sys` 바이너리 위치 확인: `which ptp4l` → 보통 **`/usr/sbin/ptp4l`**. 다르면 `.service` 파일의 `ExecStart` 경로를 수정한다.  
- 아래 경로는 **`nx` 사용자·레포 위치** 기준이다. PC가 다르면 `tsync-lidar-ptp4l.service` 안 **`ExecStart` 한 줄**을 고친다.  
- **현장(2026-04):** 라이더(192.168.1.102) = **`enp8s0`**, 그래버(192.168.2.10) = **`enp0s31f6`**, 인터넷(예) = **`enp9s0f0`** — 배선/슬롯이 바뀌면 `ip -br -4 a`로 확인.  
- **`run-ptp4l.sh`는 `sudo`를 쓰므로** systemd 유닛에서는 **직접 `ptp4l`을 호출**한다(루트로 기동).

## 1) 파일 복사

```bash
cd /home/nx/works/sensing-grabber/dev/tsync-lab/systemd
sudo cp tsync-lidar-ptp4l.service tsync-lidar-phc2sys.service /etc/systemd/system/
sudo systemctl daemon-reload
```

## 2) 검증 (일회 실행)

```bash
sudo systemctl start tsync-lidar-ptp4l.service
sudo systemctl status tsync-lidar-ptp4l.service
# 로그
journalctl -u tsync-lidar-ptp4l.service -f
```

정상이면:

```bash
sudo systemctl start tsync-lidar-phc2sys.service
sudo systemctl status tsync-lidar-phc2sys.service
```

## 3) 부팅 시 자동 시작

```bash
sudo systemctl enable tsync-lidar-ptp4l.service
sudo systemctl enable tsync-lidar-phc2sys.service
```

## 4) `timesync_ptp_master.sh` 와의 관계 (중요)

`timesync_ptp_master.sh` 는 **`killall ptp4l`** 을 호출한다.  
그래버용 스크립트를 **수동으로** 돌린 뒤에는:

```bash
sudo systemctl restart tsync-lidar-ptp4l.service
sudo systemctl restart tsync-lidar-phc2sys.service
```

또는 CoaxCapture 쪽 스크립트 **사본**에서 `killall ptp4l` 제거 후 운영한다.

## 5) 중지·비활성

```bash
sudo systemctl disable --now tsync-lidar-phc2sys.service
sudo systemctl disable --now tsync-lidar-ptp4l.service
```

## 6) 그래버용 PTP (`ptpd`)

**별 유닛**으로 두거나, 기존처럼 **수동** `timesync_ptp_master.sh enx…` 를 유지한다. **라이다 유닛보다 먼저** 둘지·`After` 로 둘지는 현장 순서에 맞춘다.

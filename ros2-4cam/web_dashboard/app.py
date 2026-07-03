#!/usr/bin/env python3

import argparse
import os
import rclpy
from rclpy.node import Node
from sensor_msgs.msg import Image
from ros2_camera.msg import PerformanceMetrics, DetectionArray, SyncStatus
from rclpy.qos import QoSProfile, ReliabilityPolicy, DurabilityPolicy
import cv2
from cv_bridge import CvBridge
import threading
import time
from flask import Flask, render_template, Response, jsonify
import json
import numpy as np

app = Flask(__name__)
bridge = CvBridge()

# 전역 변수
camera_images = {}
performance_metrics = {}
detection_data = {}
sync_status_data = {'available': False}

# cv2 없을 때 사용할 최소 JPEG (1x1 회색 픽셀)
_MINIMAL_JPEG = (
    b'\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00\xff'
    b'\xdb\x00C\x00\x08\x06\x06\x07\x06\x05\x08\x07\x07\x07\t\t\x08\n\x0c\x14\r\x0c\x0b\x0b\x0c\x19\x12\x13\x0f\x14\x1d\x1a\x1f\x1e\x1d\x1a\x1c\x1c $.\' ",#\x1c\x1c(7),01444\x1f\'9=82<.7\xff\xc0\x00\x0b\x08\x00\x01\x00\x01\x01\x01\x11\x00\xff\xc4\x00\x1f\x00\x00\x01\x05\x01\x01\x01\x01\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x01\x02\x03\x04\x05\x06\x07\x08\t\n\x0b\xff\xda\x00\x08\x01\x01\x00\x00?\x00\x7f\x80\xff\xd9'
)


class WebDashboardNode(Node):
    def __init__(self, fusion_mode=False):
        super().__init__('web_dashboard_node')
        
        # 첫 프레임 로그 추적용
        self._first_frame_logged = {}
        self.fusion_mode = fusion_mode
        
        # 파라미터 선언
        default_cameras = 1 if fusion_mode else 4
        self.declare_parameter('num_cameras', default_cameras)
        self.declare_parameter('port', 8080)
        self.declare_parameter('subscribe_sync_status', fusion_mode)
        self.declare_parameter('camera0_image_topic', '/camera0/image_raw')
        
        num_cameras = self.get_parameter('num_cameras').value
        subscribe_sync = self.get_parameter('subscribe_sync_status').value
        camera0_topic = self.get_parameter('camera0_image_topic').value
        
        # QoS 설정 (BEST_EFFORT로 지연 최소화, 카메라와 동일하게)
        qos_profile = QoSProfile(
            depth=10,
            reliability=ReliabilityPolicy.BEST_EFFORT,
            durability=DurabilityPolicy.VOLATILE
        )
        
        # 각 카메라 이미지 구독 (multi_camera_publisher의 image_raw 사용, visualization 없으면 image_raw 사용)
        self.image_subs = []
        for i in range(num_cameras):
            if fusion_mode and i == 0:
                topic = camera0_topic
            else:
                topic = f'/camera{i}/image_raw'
            sub = self.create_subscription(
                Image,
                topic,
                lambda msg, idx=i: self.image_callback(msg, idx),
                qos_profile
            )
            self.image_subs.append(sub)
        
        # 성능 메트릭 구독 (fusion 모드에서는 생략 가능)
        if not fusion_mode:
            self.metrics_sub = self.create_subscription(
                PerformanceMetrics,
                '/performance/metrics',
                self.metrics_callback,
                qos_profile
            )
        
        # fusion sync status (WBS §3 NO2)
        if subscribe_sync:
            self.sync_sub = self.create_subscription(
                SyncStatus,
                '/fusion/sync_status',
                self.sync_status_callback,
                10
            )
        
        # 검출 데이터 구독
        if not fusion_mode:
            self.detection_subs = []
            for i in range(num_cameras):
                topic = f'/camera{i}/detections'
                sub = self.create_subscription(
                    DetectionArray,
                    topic,
                    lambda msg, idx=i: self.detection_callback(msg, idx),
                    qos_profile
                )
                self.detection_subs.append(sub)
        else:
            self.detection_subs = []
        
        self.get_logger().info(
            f'웹 대시보드 노드 시작됨 (fusion_mode={fusion_mode}, cameras={num_cameras})')

    def sync_status_callback(self, msg):
        global sync_status_data
        gps_skipped = bool(msg.gps_ok and msg.gps_hz == 0.0)
        sync_status_data = {
            'available': True,
            'camera_hz': float(msg.camera_hz),
            'lidar_hz': float(msg.lidar_hz),
            'gps_hz': float(msg.gps_hz),
            'cam_lidar_delta_ms': float(msg.cam_lidar_delta_ms),
            'baseline_delta_ms': float(msg.baseline_delta_ms),
            'delta_vs_baseline_ms': float(msg.delta_vs_baseline_ms),
            'camera_ok': bool(msg.camera_ok),
            'lidar_ok': bool(msg.lidar_ok),
            'gps_ok': bool(msg.gps_ok),
            'sync_ok': bool(msg.sync_ok),
            'camera_drop': bool(msg.camera_drop),
            'lidar_drop': bool(msg.lidar_drop),
            'gps_fix_status': int(msg.gps_fix_status),
            'note': str(msg.note).strip(),
            'gps_skipped': gps_skipped and msg.gps_hz == 0.0,
            'overall_ok': bool(msg.camera_ok and msg.lidar_ok and msg.sync_ok and msg.gps_ok),
            'updated_at': time.time(),
        }

    def image_callback(self, msg, camera_id):
        try:
            # cv_bridge를 사용하여 이미지 변환
            cv_image = bridge.imgmsg_to_cv2(msg, 'bgr8')
            
            # 웹 스트리밍을 위한 리사이징 (1920x1536 -> 1280x1024로 축소하여 성능 향상)
            # GPU 가속이 가능하면 사용, 불가능하면 CPU 사용
            target_width = 1280
            target_height = 1024
            if cv_image.shape[1] != target_width or cv_image.shape[0] != target_height:
                # INTER_LINEAR는 빠른 리사이징 알고리즘
                cv_image = cv2.resize(cv_image, (target_width, target_height), interpolation=cv2.INTER_LINEAR)
            
            # JPEG 인코딩 (품질 85로 균형)
            _, buffer = cv2.imencode('.jpg', cv_image, [cv2.IMWRITE_JPEG_QUALITY, 85])
            camera_images[camera_id] = buffer.tobytes()
            
            # 첫 프레임 수신 시 로그 출력
            if camera_id not in self._first_frame_logged:
                self._first_frame_logged[camera_id] = True
                self.get_logger().info(f'카메라 {camera_id} 이미지 수신 시작: {cv_image.shape}')
        except Exception as e:
            self.get_logger().error(f'이미지 변환 오류 (카메라 {camera_id}): {str(e)}')
            import traceback
            self.get_logger().error(f'트레이스백: {traceback.format_exc()}')
            # 오류 발생 시 빈 이미지 대신 플레이스홀더 사용
            placeholder = np.zeros((480, 640, 3), dtype=np.uint8)
            cv2.putText(placeholder, f'Camera {camera_id} - Error', (50, 240), 
                       cv2.FONT_HERSHEY_SIMPLEX, 1, (255, 255, 255), 2)
            _, buffer = cv2.imencode('.jpg', placeholder, [cv2.IMWRITE_JPEG_QUALITY, 85])
            camera_images[camera_id] = buffer.tobytes()

    def metrics_callback(self, msg):
        try:
            camera_id = int(msg.camera_namespace.replace('camera', ''))
            performance_metrics[camera_id] = {
                'fps': float(msg.fps),
                'latency_ms': float(msg.latency_ms),
                'total_frames': int(msg.total_frames),
                'dropped_frames': int(msg.dropped_frames),
                'gpu_usage': float(msg.gpu_usage_percent),
                'gpu_memory': float(msg.gpu_memory_usage_percent),
                'gpu_temperature': float(msg.gpu_temperature),
                'cpu_usage': float(msg.cpu_usage_percent),
                'memory_usage': float(msg.memory_usage_percent)
            }
            # 첫 메트릭 수신 시 로그
            if not hasattr(self, '_metrics_received'):
                self._metrics_received = set()
            if camera_id not in self._metrics_received:
                self._metrics_received.add(camera_id)
                self.get_logger().info(f'카메라 {camera_id} 메트릭 수신 시작: FPS={msg.fps:.2f}, 지연={msg.latency_ms:.2f}ms')
        except Exception as e:
            self.get_logger().error(f'메트릭 콜백 오류: {e}')
            import traceback
            self.get_logger().error(f'트레이스백: {traceback.format_exc()}')

    def detection_callback(self, msg, camera_id):
        detections = []
        for det in msg.detections:
            detections.append({
                'x_min': det.x_min,
                'y_min': det.y_min,
                'x_max': det.x_max,
                'y_max': det.y_max,
                'class_label': det.class_label,
                'confidence': det.confidence,
                'class_id': det.class_id
            })
        detection_data[camera_id] = detections


def _make_placeholder_jpeg(camera_id):
    """플레이스홀더 JPEG 생성. cv2 실패 시 최소 JPEG 반환."""
    try:
        placeholder = np.zeros((480, 640, 3), dtype=np.uint8)
        cv2.putText(placeholder, f'Camera {camera_id} - Waiting...', (50, 240),
                   cv2.FONT_HERSHEY_SIMPLEX, 1, (255, 255, 255), 2)
        _, buf = cv2.imencode('.jpg', placeholder, [cv2.IMWRITE_JPEG_QUALITY, 85])
        return buf.tobytes()
    except Exception:
        return _MINIMAL_JPEG


def generate_frames(camera_id):
    print(f'[DEBUG] generate_frames 시작: 카메라 {camera_id}')
    placeholder_frame = _make_placeholder_jpeg(camera_id)
    frame_count = 0
    last_log_time = time.time()

    try:
        while True:
            if camera_id in camera_images and camera_images[camera_id]:
                frame = camera_images[camera_id]
                frame_count += 1
                if frame_count == 1:
                    print(f'[DEBUG] 카메라 {camera_id} 첫 프레임 전송: {len(frame)} bytes')
                current_time = time.time()
                if current_time - last_log_time >= 5.0:
                    print(f'[DEBUG] 카메라 {camera_id} 스트리밍 중: {frame_count} 프레임 전송')
                    last_log_time = current_time
            else:
                frame = placeholder_frame
                current_time = time.time()
                if current_time - last_log_time >= 5.0:
                    print(f'[DEBUG] 카메라 {camera_id} 대기 중 (camera_images keys: {list(camera_images.keys())})')
                    last_log_time = current_time

            yield (b'--frame\r\n'
                   b'Content-Type: image/jpeg\r\n\r\n' + frame + b'\r\n')
            time.sleep(0.033)  # ~30 FPS
    except GeneratorExit:
        print(f'[DEBUG] generate_frames 종료: 카메라 {camera_id}')
    except Exception as e:
        print(f'[ERROR] generate_frames 오류 (카메라 {camera_id}): {e}')
        import traceback
        traceback.print_exc()


@app.route('/')
def index():
    return render_template('index.html')


@app.route('/video_feed/<int:camera_id>')
def video_feed(camera_id):
    print(f'[DEBUG] /video_feed/{camera_id} 요청 받음')
    return Response(generate_frames(camera_id),
                    mimetype='multipart/x-mixed-replace; boundary=frame')


@app.route('/fusion')
def fusion_sync_page():
    return render_template('fusion_sync.html')


@app.route('/api/sync_status')
def get_sync_status():
    data = dict(sync_status_data)
    if not data.get('available'):
        return jsonify({'available': False, 'overall_ok': False})
    stale_sec = 3.0
    if time.time() - data.get('updated_at', 0) > stale_sec:
        data['available'] = True
        data['overall_ok'] = False
        data['note'] = (data.get('note') or '') + ' api_stale'
    return jsonify(data)


@app.route('/api/metrics')
def get_metrics():
    # 디버깅: performance_metrics 상태 확인
    if not performance_metrics:
        print(f"[DEBUG] performance_metrics가 비어있습니다. keys: {list(performance_metrics.keys())}")
    else:
        print(f"[DEBUG] performance_metrics keys: {list(performance_metrics.keys())}, values: {performance_metrics}")
    return jsonify(performance_metrics)


@app.route('/api/detections/<int:camera_id>')
def get_detections(camera_id):
    return jsonify(detection_data.get(camera_id, []))


def main():
    parser = argparse.ArgumentParser(description='ROS2 web dashboard')
    parser.add_argument(
        '--fusion-mode', action='store_true',
        help='Fusion sync demo: 1 camera, /fusion page, sync_status sub')
    parser.add_argument('--port', type=int, default=None)
    parser.add_argument(
        '--camera0-topic', default=None,
        help='Fusion mode MJPEG topic (default /camera0/image_raw)')
    args = parser.parse_args()
    fusion_mode = args.fusion_mode or os.environ.get('FUSION_MODE', '') in ('1', 'true', 'yes')

    rclpy.init()
    node = WebDashboardNode(fusion_mode=fusion_mode)
    from rclpy.parameter import Parameter
    params = []
    if args.port is not None:
        params.append(Parameter('port', Parameter.Type.INTEGER, args.port))
    cam0 = args.camera0_topic or os.environ.get('CAMERA0_IMAGE_TOPIC')
    if cam0:
        params.append(Parameter('camera0_image_topic', Parameter.Type.STRING, cam0))
    if params:
        node.set_parameters(params)
    
    # 별도 스레드에서 ROS2 스핀 (shutdown은 main finally에서만 호출)
    def spin_ros():
        try:
            rclpy.spin(node)
        except Exception:
            pass
        finally:
            try:
                node.destroy_node()
            except Exception:
                pass
    
    spin_thread = threading.Thread(target=spin_ros, daemon=True)
    spin_thread.start()
    
    # Flask 앱 실행
    port = node.get_parameter('port').value
    try:
        # 포트가 사용 중인지 확인하고 사용 가능한 포트 찾기
        import socket
        for attempt in range(5):  # 최대 5번 시도
            test_port = port + attempt
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            sock.settimeout(1)
            result = sock.connect_ex(('127.0.0.1', test_port))
            sock.close()
            if result != 0:  # 포트가 사용 가능
                port = test_port
                break
        else:
            print(f"사용 가능한 포트를 찾을 수 없습니다. 포트 {port}~{port+4} 모두 사용 중입니다.")
            return
        
        if attempt > 0:
            print(f"포트 {node.get_parameter('port').value}가 사용 중이어서 포트 {port}를 사용합니다.")
        
        # 실제 네트워크 IP 표시 (다른 PC에서 접속 시 사용)
        def _local_ip():
            for target in (('8.8.8.8', 80), ('10.0.0.1', 1)):
                try:
                    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                    s.settimeout(0.3)
                    s.connect(target)
                    ip = s.getsockname()[0]
                    s.close()
                    if ip and ip != '127.0.0.1':
                        return ip
                except Exception:
                    pass
            try:
                ip = socket.gethostbyname(socket.gethostname())
                return ip if ip and ip != '127.0.0.1' else None
            except Exception:
                return None
        local_ip = _local_ip()
        print(f"\n웹 대시보드 실행 중: http://127.0.0.1:{port}")
        if fusion_mode:
            print(f"Fusion sync UI: http://127.0.0.1:{port}/fusion")
        if local_ip:
            print(f"네트워크 접속: http://{local_ip}:{port}")
            if fusion_mode:
                print(f"Fusion sync UI: http://{local_ip}:{port}/fusion")
        else:
            print(f"네트워크 접속: ip addr 로 이 PC IP 확인 후 http://<IP>:{port}")
        app.run(host='0.0.0.0', port=port, debug=False, threaded=True, use_reloader=False)
    except KeyboardInterrupt:
        print("\n웹 대시보드 종료 중...")
    except OSError as e:
        if e.errno == 98:  # Address already in use
            print(f"포트 {port}가 사용 중입니다. 다른 포트를 사용하거나 기존 프로세스를 종료하세요.")
            print("기존 프로세스 종료: pkill -f 'python.*app.py'")
        else:
            print(f"오류 발생: {e}")
    finally:
        try:
            rclpy.shutdown()
        except Exception:
            pass


if __name__ == '__main__':
    main()

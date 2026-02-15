#include <opencv2/opencv.hpp>
#include <thread>
#include <atomic>
#include <mutex>
#include <queue>
#include <chrono>
#include <iostream>

// 带时间戳的帧结构
struct TimestampedFrame {
    cv::Mat frame;
    uint64_t timestamp_us;
};

// 摄像头采集类
class CameraCapture {
public:
    CameraCapture(int id, 
                  const std::string& backend, 
                  const std::string& format,
                  int width, 
                  int height) 
        : deviceID(id), isRunning(false) {
        
        if (backend == "gstreamer") {
            // OV5640专用GStreamer管道
            // UYVY → videoconvert → BGR
            std::string pipe = "v4l2src device=/dev/video" + std::to_string(id) + 
                             " ! video/x-raw,format=" + format + 
                             ",width=" + std::to_string(width) + 
                             ",height=" + std::to_string(height) + 
                             ",framerate=30/1 ! videoconvert ! video/x-raw,format=BGR ! "
                             "appsink sync=false drop=true max-buffers=1";
            cap.open(pipe, cv::CAP_GSTREAMER);
            std::cout << "Opening camera " << id << " with GStreamer: " << pipe << std::endl;
            
        } else {
            // USB摄像头用V4L2后端
            cap.open(id, cv::CAP_V4L2);
            if (cap.isOpened()) {
                // 设置格式
                int fourcc = cv::VideoWriter::fourcc(format[0], format[1], format[2], format[3]);
                cap.set(cv::CAP_PROP_FOURCC, fourcc);
                cap.set(cv::CAP_PROP_FRAME_WIDTH, width);
                cap.set(cv::CAP_PROP_FRAME_HEIGHT, height);
                cap.set(cv::CAP_PROP_FPS, 30);
                
                // 验证设置是否成功
                int actual_fourcc = static_cast<int>(cap.get(cv::CAP_PROP_FOURCC));
                int actual_width = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
                int actual_height = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));
                
                std::cout << "Camera " << id << " configured: " 
                          << "fourcc=" << std::string((char*)&actual_fourcc, 4)
                          << ", " << actual_width << "x" << actual_height << std::endl;
            }
        }
        
        if (!cap.isOpened()) {
            throw std::runtime_error("Failed to open camera /dev/video" + std::to_string(id));
        }
    }

    ~CameraCapture() {
        stop();
    }

    void start() {
        isRunning = true;
        captureThread = std::thread([this]() {
            while (isRunning) {
                cv::Mat frame;
                if (cap.read(frame) && !frame.empty()) {
                    auto now = std::chrono::steady_clock::now();
                    uint64_t ts = std::chrono::duration_cast<std::chrono::microseconds>(
                        now.time_since_epoch()).count();
                    
                    std::lock_guard<std::mutex> lock(frameMutex);
                    latestFrame = {frame.clone(), ts};
                    frameCount++;
                } else {
                    std::cerr << "Warning: Failed to read frame from camera " << deviceID << std::endl;
                }
            }
        });
    }

    void stop() {
        isRunning = false;
        if (captureThread.joinable()) {
            captureThread.join();
        }
    }

    TimestampedFrame getLatestFrame() {
        std::lock_guard<std::mutex> lock(frameMutex);
        return latestFrame;
    }

    int getFrameCount() const { return frameCount.load(); }

private:
    cv::VideoCapture cap;
    int deviceID;
    std::atomic<bool> isRunning;
    std::thread captureThread;
    std::mutex frameMutex;
    TimestampedFrame latestFrame;
    std::atomic<int> frameCount{0};
};

// 帧同步器
class FrameSynchronizer {
public:
    static constexpr int64_t SYNC_THRESHOLD_US = 16000; // ±16ms

    FrameSynchronizer() {
        // 启动监控线程
        monitorThread = std::thread([this]() {
            while (running) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
                printStats();
            }
        });
    }

    ~FrameSynchronizer() {
        running = false;
        if (monitorThread.joinable()) {
            monitorThread.join();
        }
    }

    void pushFrame(int cam_id, const cv::Mat& frame) {
        auto now = std::chrono::steady_clock::now();
        uint64_t ts = std::chrono::duration_cast<std::chrono::microseconds>(
            now.time_since_epoch()).count();

        std::lock_guard<std::mutex> lock(mutex_);
        if (cam_id == 0) {
            queue0_.push({frame.clone(), ts});
            if (queue0_.size() > 10) queue0_.pop(); // 保护性丢弃
        } else {
            queue1_.push({frame.clone(), ts});
            if (queue1_.size() > 10) queue1_.pop();
        }
    }

    bool getSyncedPair(cv::Mat& out0, cv::Mat& out1) {
        std::lock_guard<std::mutex> lock(mutex_);

        if (queue0_.empty() || queue1_.empty()) {
            return false;
        }

        TimestampedFrame f0 = queue0_.front();
        TimestampedFrame f1 = queue1_.front();

        int64_t diff = static_cast<int64_t>(f0.timestamp_us) - static_cast<int64_t>(f1.timestamp_us);
        int64_t abs_diff = std::abs(diff);

        if (abs_diff < SYNC_THRESHOLD_US) {
            out0 = f0.frame;
            out1 = f1.frame;
            queue0_.pop();
            queue1_.pop();
            sync_success_++;
            return true;
        } else {
            if (diff > 0) {
                queue1_.pop(); // f1过旧
            } else {
                queue0_.pop(); // f0过旧
            }
            sync_fail_++;
            return false;
        }
    }

    double getSyncRate() const {
        int64_t total = sync_success_ + sync_fail_;
        if (total == 0) return 0.0;
        return static_cast<double>(sync_success_) / total * 100.0;
    }

private:
    void printStats() {
        std::lock_guard<std::mutex> lock(mutex_);
        std::cout << "\n[SYNC STATS] Success: " << sync_success_ 
                  << ", Fail: " << sync_fail_ 
                  << ", Rate: " << getSyncRate() << "%"
                  << ", Queue0: " << queue0_.size()
                  << ", Queue1: " << queue1_.size() << std::endl;
    }

    std::mutex mutex_;
    std::queue<TimestampedFrame> queue0_, queue1_;
    std::atomic<int64_t> sync_success_{0};
    std::atomic<int64_t> sync_fail_{0};
    std::thread monitorThread;
    std::atomic<bool> running{true};
};

// 主函数
int main() {
    try {
        std::cout << "=== 异构双目全景拼接系统 - 阶段1 ===\n";
        std::cout << "正在初始化摄像头...\n";

        // OV5640 (设备1, CSI接口, GStreamer后端, UYVY格式)
        CameraCapture cam0(1, "gstreamer", "UYVY", 640, 480);
        
        // USB摄像头 (设备2, UVC接口, V4L2后端, YUY2格式)
        CameraCapture cam1(2, "v4l2", "YUY2", 640, 480);

        // 同步器
        FrameSynchronizer sync;

        std::cout << "启动采集线程...\n";
        cam0.start();
        cam1.start();

        // 创建显示窗口
        cv::namedWindow("Camera0 (OV5640)", cv::WINDOW_NORMAL);
        cv::namedWindow("Camera1 (USB)", cv::WINDOW_NORMAL);
        cv::namedWindow("Synced Pair", cv::WINDOW_NORMAL);

        std::cout << "\n运行中... 按 'q' 退出\n";
        std::cout << "按 's' 保存当前帧对\n";

        char key = 0;
        int saved_count = 0;

        while (key != 'q') {
            // 获取最新帧并推送到同步器
            auto frame0 = cam0.getLatestFrame();
            auto frame1 = cam1.getLatestFrame();

            if (!frame0.frame.empty()) {
                cv::imshow("Camera0 (OV5640)", frame0.frame);
                sync.pushFrame(0, frame0.frame);
            }
            if (!frame1.frame.empty()) {
                cv::imshow("Camera1 (USB)", frame1.frame);
                sync.pushFrame(1, frame1.frame);
            }

            // 尝试获取同步帧对
            cv::Mat synced0, synced1;
            if (sync.getSyncedPair(synced0, synced1)) {
                // 并排显示
                cv::Mat combined;
                cv::hconcat(synced0, synced1, combined);
                
                // 显示同步状态
                std::string status = cv::format("SYNCED | Rate: %.1f%%", sync.getSyncRate());
                cv::putText(combined, status, cv::Point(10, 30), 
                           cv::FONT_HERSHEY_SIMPLEX, 0.8, cv::Scalar(0, 255, 0), 2);

                cv::imshow("Synced Pair", combined);

                // 保存帧对（用于后续标定）
                if (key == 's') {
                    cv::imwrite("calib_0_" + std::to_string(saved_count) + ".png", synced0);
                    cv::imwrite("calib_1_" + std::to_string(saved_count) + ".png", synced1);
                    std::cout << "Saved frame pair #" << saved_count << std::endl;
                    saved_count++;
                }
            }

            key = cv::waitKey(30);
        }

        // 清理
        cam0.stop();
        cam1.stop();
        cv::destroyAllWindows();

        std::cout << "\n=== 程序正常退出 ===\n";
        std::cout << "Final sync rate: " << sync.getSyncRate() << "%\n";

    } catch (const std::exception& e) {
        std::cerr << "\n[ERROR] " << e.what() << std::endl;
        std::cerr << "请检查摄像头连接和权限！" << std::endl;
        return -1;
    }

    return 0;
}
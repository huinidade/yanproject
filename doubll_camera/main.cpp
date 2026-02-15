#include <opencv2/opencv.hpp>
#include <iostream>
#include "CameraCapture.h"
#include "FrameSynchronizer.h"

int main() {
    try {
        std::cout << "=== 异构双目全景拼接系统 - 阶段1 ===\n";
        std::cout << "正在初始化摄像头...\n";

        // OV5640 (设备1, CSI接口, GStreamer后端, UYVY格式)
        // 注意：这里必须使用 UYVY，因为 media-ctl 配置的是 UYVY
        CameraCapture cam0(1, "gstreamer", "UYVY", 320, 240);
        
        // USB摄像头 (设备2, UVC接口, V4L2后端, YUY2格式)
        CameraCapture cam1(2, "v4l2", "YUY2", 320, 240);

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
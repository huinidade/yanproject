#include "CameraCapture.h"
#include <iostream>
#include <cstdlib>

CameraCapture::CameraCapture(int id, 
                             const std::string& backend, 
                             const std::string& format,
                             int width, 
                             int height) 
    : deviceID(id), isRunning(false) {
    
    if (backend == "gstreamer") {
        // OV5640专用GStreamer管道
        
        // 配置 media-ctl (针对 OV5640)
        // 根据 media-ctl -p -d /dev/media1 的输出，OV5640 在 /dev/media1 上
        std::string media_cmd = "media-ctl -d /dev/media1 -V \"'ov5640 1-003c':0 [fmt:UYVY8_2X8/" 
                              + std::to_string(width) + "x" + std::to_string(height) + "@1/30]\"";
        std::cout << "Configuring media-ctl: " << media_cmd << std::endl;
        int ret = std::system(media_cmd.c_str());
        if (ret != 0) {
            std::cerr << "Warning: media-ctl configuration failed!" << std::endl;
        }

        std::string pipe = "v4l2src device=/dev/video" + std::to_string(id) + 
                         " ! video/x-raw";
        
        // 只有当指定了具体格式且不是ANY时才强制格式
        if (!format.empty() && format != "ANY") {
            pipe += ",format=" + format;
        }
                         
        pipe += ",width=" + std::to_string(width) + 
                ",height=" + std::to_string(height) + 
                ",framerate=30/1 ! videoconvert ! video/x-raw,format=BGR ! "
                "appsink sync=false drop=true max-buffers=1";
        
        cap.open(pipe, cv::CAP_GSTREAMER);
        std::cout << "Opening camera " << id << " with GStreamer: " << pipe << std::endl;
        
    } else {
        // USB摄像头用V4L2后端
        cap.open(id, cv::CAP_V4L2);
        if (cap.isOpened()) {
            int fourcc = cv::VideoWriter::fourcc(format[0], format[1], format[2], format[3]);
            cap.set(cv::CAP_PROP_FOURCC, fourcc);
            cap.set(cv::CAP_PROP_FRAME_WIDTH, width);
            cap.set(cv::CAP_PROP_FRAME_HEIGHT, height);
            cap.set(cv::CAP_PROP_FPS, 30);
            
            // 验证设置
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

CameraCapture::~CameraCapture() {
    stop();
}

void CameraCapture::start() {
    isRunning = true;
    captureThread = std::thread([this]() {
        while (isRunning) {
            cv::Mat frame;
            if (cap.read(frame) && !frame.empty()) {
                auto now = std::chrono::steady_clock::now();
                uint64_t ts = std::chrono::duration_cast<std::chrono::microseconds>(
                    now.time_since_epoch()).count();
                
                std::lock_guard<std::mutex> lock(frameMutex);
                latestFrame = TimestampedFrame{frame.clone(), ts};
                frameCount++;
            } else {
                std::cerr << "Warning: Failed to read frame from camera " << deviceID << std::endl;
            }
        }
    });
}

void CameraCapture::stop() {
    isRunning = false;
    if (captureThread.joinable()) {
        captureThread.join();
    }
}

TimestampedFrame CameraCapture::getLatestFrame() {
    std::lock_guard<std::mutex> lock(frameMutex);
    return latestFrame;
}

int CameraCapture::getFrameCount() const { 
    return frameCount.load(); 
}
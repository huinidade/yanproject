#ifndef FRAMESYNCHRONIZER_H
#define FRAMESYNCHRONIZER_H

#include <opencv2/opencv.hpp>
#include <queue>
#include <mutex>
#include <atomic>
#include <thread>

// ✅ 前向声明，避免循环包含
struct TimestampedFrame;

class FrameSynchronizer {
public:
    static constexpr int64_t SYNC_THRESHOLD_US = 16000;
    
    FrameSynchronizer();
    ~FrameSynchronizer();
    
    void pushFrame(int cam_id, const cv::Mat& frame);
    bool getSyncedPair(cv::Mat& out0, cv::Mat& out1);
    double getSyncRate() const;
    void resetStats();

private:
    void printStats();
    
    std::mutex mutex_;
    std::queue<struct TimestampedFrame> queue0_, queue1_;  // ✅ 使用 struct 关键字
    std::atomic<int64_t> sync_success_{0};
    std::atomic<int64_t> sync_fail_{0};
    std::thread monitorThread;
    std::atomic<bool> running{true};
};

#endif
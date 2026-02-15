#include "FrameSynchronizer.h"
#include "TimestampedFrame.h"  // ✅ 包含定义
#include <iostream>
#include <chrono>
FrameSynchronizer::FrameSynchronizer() {
    // 启动监控线程
    monitorThread = std::thread([this]() {
        while (running) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            printStats();
        }
    });
}

FrameSynchronizer::~FrameSynchronizer() {
    running = false;
    if (monitorThread.joinable()) {
        monitorThread.join();
    }
}

void FrameSynchronizer::pushFrame(int cam_id, const cv::Mat& frame) {
    auto now = std::chrono::steady_clock::now();
    uint64_t ts = std::chrono::duration_cast<std::chrono::microseconds>(
        now.time_since_epoch()).count();

    std::lock_guard<std::mutex> lock(mutex_);
    auto& queue = (cam_id == 0) ? queue0_ : queue1_;
    queue.push(TimestampedFrame{frame.clone(), ts});
    if (queue.size() > 10) queue.pop(); // 防止内存爆炸
}

bool FrameSynchronizer::getSyncedPair(cv::Mat& out0, cv::Mat& out1) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (queue0_.empty() || queue1_.empty()) {
        return false;
    }

    TimestampedFrame f0 = queue0_.front();
    TimestampedFrame f1 = queue1_.front();

    int64_t diff = static_cast<int64_t>(f0.timestamp_us) - 
                   static_cast<int64_t>(f1.timestamp_us);
    int64_t abs_diff = std::abs(diff);

    if (abs_diff < SYNC_THRESHOLD_US) {
        out0 = f0.frame;
        out1 = f1.frame;
        queue0_.pop();
        queue1_.pop();
        sync_success_++;
        return true;
    } else {
        (diff > 0) ? queue1_.pop() : queue0_.pop();
        sync_fail_++;
        return false;
    }
}

double FrameSynchronizer::getSyncRate() const {
    int64_t total = sync_success_ + sync_fail_;
    return total ? (static_cast<double>(sync_success_) / total * 100.0) : 0.0;
}

void FrameSynchronizer::resetStats() {
    sync_success_ = 0;
    sync_fail_ = 0;
}

void FrameSynchronizer::printStats() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::cout << "\n[SYNC STATS] Success: " << sync_success_ 
              << ", Fail: " << sync_fail_ 
              << ", Rate: " << getSyncRate() << "%"
              << ", Queue0: " << queue0_.size()
              << ", Queue1: " << queue1_.size() << std::endl;
}
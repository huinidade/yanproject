#ifndef TIMESTAMPEDFRAME_H
#define TIMESTAMPEDFRAME_H
#include <cstdint>
#include <opencv2/opencv.hpp>

struct TimestampedFrame {
  cv::Mat frame;
  uint64_t timestamp_us;

  TimestampedFrame() : timestamp_us(0) {}
  TimestampedFrame(cv::Mat f, uint64_t t) : frame(f), timestamp_us(t) {}
};

#endif

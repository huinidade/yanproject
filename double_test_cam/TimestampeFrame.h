#ifndef TIMESTAMPEFRAME_H
#define TIMESTAMPEFRAME_H

#include "opencv2/opencv_modules.hpp"
#include <bits/stdint-uintn.h>
#include <cstdint>

struct TimestampeFrame {
  cv::Mat frame;
  uint64_t timestamp_us = 0;
};

#endif

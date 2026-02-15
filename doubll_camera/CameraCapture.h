#ifndef CAMERACAPTURE_H
#define CAMERACAPTURE_H
#include "TimestampedFrame.h"
#include "atomic"
#include "mutex"
#include "opencv2/opencv.hpp"
#include "thread"
#include <opencv2/videoio.hpp>

class CameraCapture {
public:
  CameraCapture(int id, const std::string &backend, const std::string &faomat,
                int width, int height);
  ~CameraCapture();

  void start();
  void stop();
  TimestampeFrame getLastFrame();
  int getFrameCount() const;

private:
  cv::VideoCapture cap;
  int diviceID;
  std::atomic<bool> isRunning;
  std::thread captureThread;
  std::mutex frameMutex;
  TimestampeFrame latestFrame;
  std::atomic<int> framecount{0};
};
#endf

#ifndef CAMERACAPTURE
#define CAMERACAPTURE

#include "TimestampeFrame.h"
#include <atomic>
#include <mutex>
#include <opencv2/opencv.hpp>
#include <opencv2/videoio.hpp>
#include <string>
#include <thread>
#include <type_traits>

class CameraCapture {
public:
  CameraCapture(int id, const std::string &backend, const std::string &format,
                int width, int height);
  ~CameraCapture();

  void start();
  void stop();
  TimestampeFrame getLatestFrame();
  int getFrameCount() const;

private:
  cv::VideoCapture cap;
  int deviceID;
  std::atomic<bool> isRunning;
  std::thread captureThread;
  std::mutex frameMutex;
  TimestampeFrame latestFrame;
  std::atomic<int> frameCount{0};
};
#endif


#include "CameraCapture.h"
#include <iostream>
#include <opencv2/videoio.hpp>
CameraCapture::CameraCapture(int id, const std::string &backend,
                             const std::string &format, int width, int height)
    : deviceID(id), isRunning(false) {
  if (backend == "gstreamer") {
    std::string pipe =
        "v4l2src device=/dev/video" + std::to_string(id) +
        " ! video/x-raw,format=" + format + ",width=" + std::to_string(width) +
        ",height=" + std::to_string(height) +
        ",framerate=30/1 ! videoconvert ! video/x-raw,format=BGR ! "
        "appsink sync=false drop=true max-buffers=1";
  } else {
    cap.open(pipe, cv::CAP_V4L2);
    if (cap.isOpened()) {
      int fourcc =
          cv::VideoWriter::fourcc(format[0], format[1], format[2], format[3]);
      cap.set(cv::CAP_PROP_FOURCC, fourcc);
      cap.set(cv::CAP_PROP_FRAME_WIDTH, width);
      cap.set(cv::CAP_PROP_FRAME_HEIGHT, height);
      cap.set(cv::CAP_PROP_FPS, 30);

      // 验证设置
      int actual_fourcc = static_cast<int>(cap.get(cv::CAP_PROP_FOURCC));
      int actual_width = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_WIDTH));
      int actual_height = static_cast<int>(cap.get(cv::CAP_PROP_FRAME_HEIGHT));

      std::cout << "Camera " << id << " configured: "
                << "fourcc=" << std::string((char *)&actual_fourcc, 4) << ", "
                << actual_width << "x" << actual_height << std::endl;
    }
  }
  if (!cap.isOpened()) {
    throw std::runtime_error("Failed to open camera /dev/video" +
                             std::to_string(id));
  }
}

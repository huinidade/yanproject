#include "camera.h"
#include <QDebug>
#include <QDateTime>
#include <QtGlobal>

Camera::Camera(QObject* parent)
    : QObject(parent)
    , capture(nullptr)
{
}

bool Camera::openCamera(int deviceId)
{
    if (capture) {
        if (capture->isOpened())
            capture->release();
    } else {
        capture = new cv::VideoCapture();
    }

    bool ok = capture->open(deviceId);
    if (ok) {
        // 打开成功后再设置格式，i.MX6UL 常用 UYVY
        capture->set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('U','Y','V','Y'));
        capture->set(cv::CAP_PROP_FRAME_WIDTH, 640);
        capture->set(cv::CAP_PROP_FRAME_HEIGHT, 480);
        qDebug() << QDateTime::currentDateTime().toString(Qt::ISODate)
                 << "Camera" << deviceId << "opened at" << capture->get(cv::CAP_PROP_FRAME_WIDTH)
                 << "x" << capture->get(cv::CAP_PROP_FRAME_HEIGHT);
    } else {
        qDebug() << "Camera" << deviceId << "failed to open";
    }
    return ok;
}

bool Camera::isOpened() const
{
    return capture && capture->isOpened();
}

cv::Mat Camera::grabFame()
{
    cv::Mat frame;
    if (capture && capture->isOpened()) {
        capture->read(frame);
        if (!frame.empty()) {
            qDebug().noquote() << QDateTime::currentDateTime().toString(Qt::ISODate)
                               << "Captured frame" << frame.cols << "x" << frame.rows;
        }
    }
    return frame;
}

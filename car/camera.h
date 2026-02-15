#ifndef CAMERA_H
#define CAMERA_H
#include <QImage>
#include <QTimer>
#include <QThread>
#include "opencv2/core/core.hpp"
#include "opencv2/highgui/highgui.hpp"
#include "opencv2/imgproc.hpp"
#include <iostream>
#include<QTimer>
#include<QMutex>
#include<QElapsedTimer>
QT_BEGIN_NAMESPACE
#if 0
namespace cv {
    class VideoCapture;
    class Mat;

}
#endif
class Camera :public QObject{
    Q_OBJECT
public:
    Camera(QObject *parent = nullptr);

    bool openCamera (int deviceId);
    bool isOpened() const;
    cv::Mat grabFame();

private:
    cv::VideoCapture *capture ;
    QTimer *m_timer;
    QMutex *m_mutex;
    bool m_isOpen;
    bool m_isCapturing;
    int m_currentDeviceID;
    QElapsedTimer *m_fpsTimer;
    int m_framerCount;




};


#endif // CAMERA_H

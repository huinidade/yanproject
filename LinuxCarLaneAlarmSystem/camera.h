#ifndef CAMERA_H
#define CAMERA_H
//export OPENCV_VIDEOIO_V4L2_USE_LIBV4L=0

#include <QObject>
#include <QList>
#include<QString>
#include<QTimer>
#include<QMutex>
#include<QMutexLocker>
#include<QElapsedTimer>
#include <opencv2/opencv.hpp>
#include <opencv2/videoio/videoio_c.h>
#include<QImage>
#include<opencv2/highgui.hpp>
#include"imageProcessor.h"
#include <QThread>
#include <QQueue>
#include <QWaitCondition>

namespace cv {
    class VideoCapture;
    class Mat;
}

#ifndef DEBUG_CAMERA
#define qDebug_camera if (false) qDebug
#else
#define qDebug_camera qDebug
#endif

// 异步 RTSP 推流线程
class RtspWorker : public QThread {
    Q_OBJECT
public:
    explicit RtspWorker(QObject* parent = nullptr);
    ~RtspWorker();

    void pushFrame(const cv::Mat& frame);
    void stop();
    bool isRunning() const { return m_running; }

protected:
    void run() override;

private:
    QMutex m_mutex;
    QWaitCondition m_condition;
    QQueue<cv::Mat> m_queue;
    bool m_stop;
    bool m_running;
    cv::VideoWriter* m_writer;
};

class Camera: public QObject
{
    Q_OBJECT
public:
    explicit Camera(QObject*parent = nullptr );
    ~Camera();
    QList<int> scanCameras();
    int m_frameCount;
    cv::VideoCapture *m_videoCapture;
    // QTimer *m_timer; // Removed: Using self-triggering loop
    QMutex *m_mutex;
    QElapsedTimer *m_fpsTimer;
    QImage *image;
    bool is_Open;
    bool is_Captureing;
    int m_deviceID;
    int m_currentCamera;

    bool isCameraExisit(int deviceID);

    //imgae process;
    void setProcessEnable(bool enable);
    void setProcessMode(int mode);
    bool isProcessorEnanble(bool enable);
    int getProcessingMode(int mode);
    imageProcessor* getImageProcessor();
public slots:
    bool openCamera(int deviceID);
//    bool openCamera_V4L2(int deviceID);
    void closeCamera(int deviceID);
    void startCapture();
    void stopCapture();
    void scanCamerasAsync(); // New async slot

public:
    bool isOpen() const ;
    bool isCaptureing()const ;

private:
    bool isFileExists(const QString &path);
    void configureCameraHardware(int deviceID);

signals:
    void camersFound(const QList<int> &cameraList);
    void cameraError( const QString &message);
    void cameraOpened(bool success); // New signal
    void newFrame(const QImage& frame);
    void status(const QString &message);
    //imgageprocess
    void processingToggled(bool enabled);
    void processingModeChanged(int mode);


    void brightnessDetected(double value);
    void nightModeChanged(bool isNight);
    void laneFitted(const LaneLine& left, const LaneLine& right, double offset);
private slots:
    void captureFrame();
    bool readFrame(cv::Mat &frame);
private:
    QImage cvMatToImage(const cv::Mat &frame);


    RtspWorker * m_rtspWorker;
    bool m_isStreaming;
    void initRTSP();
    void stopRTSP();

private:
    imageProcessor * m_processor;
    bool m_processorEnable;
    int m_processorMode;


};

#endif // CAMERA_H

#ifndef CAMERA_H
#define CAMERA_H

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
#include"imageProcessor.h"
namespace cv {
    class VideoCapture;
    class Mat;
}
class Camera: public QObject
{
    Q_OBJECT
public:
    explicit Camera(QObject*parent = nullptr );
    ~Camera();
    QList<int> scanCameras();
    int m_frameCount;
    cv::VideoCapture *m_videoCapture;
    QTimer *m_timer;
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
    void closeCamera(int deviceID);
    void startCapture();
    void stopCapture();

public:
    bool isOpen() const ;
    bool isCaptureing()const ;

private:
    bool isFileExists(const QString &path);

signals:
    void camersFound(const QList<int> &cameraList);
    void cameraError( const QString &message);
    void newFrame(const QImage& frame);
    void status(const QString &message);
    //imgageprocess
    void processingToggled(bool enabled);
    void processingModeChanged(int mode);
private slots:
    void captureFrame();
    bool readFrame(cv::Mat &frame);
private:
    QImage cvMatToImage(const cv::Mat &frame);

private:
    imageProcessor * m_processor;
    bool m_processorEnable;
    int m_processorMode;


};

#endif // CAMERA_H

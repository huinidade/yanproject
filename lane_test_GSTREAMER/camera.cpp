#include "camera.h"
#include<QFile>
#include<QDebug>
Camera::Camera(QObject *parent)
    :QObject(parent)
    ,m_videoCapture(nullptr)
    ,is_Open(false),
     is_Captureing(false),
     m_frameCount(0),
     m_deviceID(-1),
     m_currentCamera(1)
   ,m_processor(new imageProcessor(this))
   ,m_processorEnable(true)
   ,m_processorMode(2)
{
    qDebug()<<"Camera Module Initing... ";
    m_timer = new QTimer(this);
    m_mutex = new QMutex();
    m_fpsTimer = new QElapsedTimer();
    
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer,&QTimer::timeout,this,&Camera::captureFrame);
    // m_timer->start(); // Don't start timer in constructor, wait for startCapture()
    qDebug()<<"Have inited";

}
Camera::~Camera(){
    stopCapture();
    if(m_videoCapture) {
        delete m_videoCapture;
        m_videoCapture = nullptr;
    }
    if(m_mutex) {
        delete m_mutex;
        m_mutex = nullptr;
    }
    if(m_fpsTimer) {
        delete m_fpsTimer;
        m_fpsTimer = nullptr;
    }
    qDebug()<<"Canera Module Destroyed";
}

QList<int> Camera::scanCameras()
{
    QList<int> cameras;
    qDebug()<<"Scaning the cameras...";
    for (int i = 0; i < 3; ++i) {
        QString devicePath  = QString("/dev/video%1").arg(i);

        if (isFileExists(devicePath)){
            cameras.append(i);
            qDebug()<<"Detected the Cameras :"<<devicePath;
        }
    }
        if(cameras.isEmpty()){
            qDebug()<<"Detect Failed!";
            emit cameraError("Can not find the device");
        }
        else{
            qDebug()<<"Detected"<<cameras.size()<<"cameras";
            emit camersFound(cameras);
        }
        return cameras;
}
bool Camera::isFileExists(const QString &path){
    QFile file(path);
    return file.exists();
}
bool Camera::isCameraExisit(int deviceID){
    QString devicePath = QString("/dev/video%1").arg(deviceID);
    return isFileExists(devicePath);
}
bool Camera:: openCamera(int deviceID){
    QMutexLocker locker(m_mutex);
    if(is_Open&&m_deviceID!=deviceID){
        closeCamera(m_deviceID);
    }
    if (is_Open&&m_deviceID==deviceID){
        qDebug()<<"The Camera have been correctly opened";
        return true;
    }
    if(!isCameraExisit(deviceID)){
        emit cameraError(QString("Can not find the /dev/video %1").arg(deviceID));
        return false;
    }



    
    try{
        // Ensure m_videoCapture is allocated
        if (!m_videoCapture) {
            m_videoCapture = new cv::VideoCapture();
        }
        
        QString pipeline = QString(
            "v4l2src device=/dev/video%1 ! "
            "video/x-raw,format=UYVY,width=320,height=240 ! "
            "appsink name=appsink sync=false drop=true max-buffers=1"
            ).arg(deviceID);
            
        qDebug()<<"Trying to create the Gstreamer PIPELINE :"<<pipeline;

        if (m_videoCapture->open(pipeline.toStdString(), cv::CAP_GSTREAMER)){
            qDebug()<<"Create pipeline susecssly!";
        } else {
            qDebug()<<"Failed to create the GStreamer PIPELINE";
            emit cameraError(QString("Failed to create pipeline"));
            
            m_videoCapture->release(); 
            return false; // Don't try fallback to avoid crash if driver is in bad state
            
            /* Fallback removed to prevent segfault and force GStreamer fix
            // V4L2 fallback
            if (!m_videoCapture->open(deviceID, CV_CAP_V4L2)) {
                emit cameraError(QString("Can not use the cameras: %1").arg(deviceID));
                return false;
            }
            
            // 尝试设置低分辨率以提高性能
            m_videoCapture->set(cv::CAP_PROP_FRAME_WIDTH, 320);
            m_videoCapture->set(cv::CAP_PROP_FRAME_HEIGHT, 240);
            m_videoCapture->set(cv::CAP_PROP_FRAME_FPS, 30);
            */
        }

        is_Open = true;
        m_currentCamera = deviceID;
        m_deviceID = deviceID;

        qDebug()<<QString("Open the camera:%1 sussessly").arg(deviceID);
        emit status(QString("Open the camera:%1 sussessly").arg(deviceID));
        return true;
    }catch (const std::exception&e){
        emit cameraError(QString("Camer aAbnormal!"));
        if (m_videoCapture){
            delete m_videoCapture;
            m_videoCapture = nullptr;
        }
        return false;
    }
}



void Camera::closeCamera(int deviceID){
   QMutexLocker locker(m_mutex);
   stopCapture();
   if(m_videoCapture){
       if(m_videoCapture->isOpened())
       {
           m_videoCapture->release();
       }

       delete m_videoCapture;
       m_videoCapture = nullptr;
   }
   is_Open = false;
   m_currentCamera = -1;
   qDebug()<<"The camera clseed";
   emit status(QString("The camera status is close"));
}
void Camera::startCapture(){
    QMutexLocker locker(m_mutex);
    if (!is_Open){
        emit cameraError(QString("Please open the camera"));
        qDebug()<<"The camera have not open now,please open the cameras";
        return;
    }
    if(is_Captureing){
        qDebug()<<"The cmaera is workong now";
        return;
    }
    // 33ms is approx 30fps. 
    m_timer->start(33);
    is_Captureing = true;
    m_frameCount = 0;
    m_fpsTimer->restart();
    qDebug()<<"Starting to capture...";
    emit status(QString("Capturing.."));
}
void Camera::stopCapture(){
    QMutexLocker locker(m_mutex);
    if (is_Captureing){
        m_timer->stop();
        is_Captureing = false;
        if (m_fpsTimer->elapsed()>0){
            int fps = m_frameCount+1000/m_fpsTimer->elapsed();
            qDebug()<<"Stoping capturing, the average fps is :"<<fps;
        }
        qDebug()<<"Stoped capturing";
        emit status(QString("capturing status is stop"));

    }
}
bool Camera::isOpen() const {
    return is_Open;
}
bool Camera::isCaptureing()const {
    return is_Captureing;
}
void Camera::captureFrame()
{
    QMutexLocker locker(m_mutex);
    if (!isOpen()||!m_videoCapture){
        qDebug()<<"The camera is close status, please open the camera";
        return;
    }
    cv::Mat frame;
    if (readFrame(frame))
    {
        if (!frame.empty()){
            cv::Mat processedFrame;
            if (m_processorEnable&&m_processor)
            {
                processedFrame = m_processor->process(frame);
            }else{
                processedFrame= frame.clone();
            }
            if (m_processorEnable){
                std::string statusText;
                switch (m_processorMode) {
                case 0:
                    statusText = "Mode: No Processing";
                    break;
                case 1:
                    statusText = "Mode: Basic";
                    break;
                case 2:
                    statusText = "Mode: Hough";
                    break;
                default:
                    statusText = "Mode: Unknown";
                    break;
                }
                cv::putText(processedFrame,statusText,
                            cv::Point(10,processedFrame.rows-10)
                            ,cv::FONT_HERSHEY_SIMPLEX,
                            0.5
                            ,cv::Scalar(255,255,255)
                            ,1);
            }

            QImage image = cvMatToImage(processedFrame);
            emit newFrame(image); // Emit the signal!
            m_frameCount++;
            if (m_fpsTimer->elapsed()>=1000){
                int fps = m_frameCount*1000/m_fpsTimer->elapsed(); // Fix calculation order
                qDebug()<<"Capturing, the average fps is :"<<fps;
                qDebug()<<"Process Mode: "<<m_processorMode
                       <<"Process Enable";

                // qDebug()<<"Now thefps is :"<<fps;
                m_frameCount = 0;
                m_fpsTimer->restart();
            }
        }
    }
}
bool Camera::readFrame(cv::Mat &frame){
    if (!m_videoCapture || !m_videoCapture->isOpened()){
        return false;
    }
    try{
        m_videoCapture->read(frame);
        return true; // Return true if read attempted
    }catch(const std:: exception&e){
        qDebug()<<"Abnormal read the frame";
        return false;
    }

}
QImage Camera ::cvMatToImage(const cv::Mat &frame){
    if(frame.empty()){
        return QImage();
    }
    switch (frame.type()) {
    case CV_8UC1:
        return QImage(frame.data,frame.cols,frame.rows,static_cast<int>(frame.step),
                      QImage::Format_Grayscale8).copy();
        break;
    case CV_8UC2: // UYVY (YUV422) - 2 bytes per pixel
        {
            // Convert UYVY to RGB for display
            // This is done on CPU but with NEON optimization in OpenCV it's fast
            cv::Mat rgb;
            cv::cvtColor(frame, rgb, cv::COLOR_YUV2RGB_UYVY);
            return QImage(rgb.data, rgb.cols, rgb.rows,
                          static_cast<int>(rgb.step),
                          QImage::Format_RGB888).copy();
        }
    case CV_8UC3:  // BGR (Standard OpenCV format)
           {
               // Pipeline now outputs BGR, so we need to swap to RGB for Qt
               // QImage::Format_RGB888 expects R-G-B order.
               // Since input is B-G-R, we can use rgbSwapped() which is optimized.
               QImage image(frame.data, frame.cols, frame.rows,
                            static_cast<int>(frame.step),
                            QImage::Format_RGB888);
               return image.rgbSwapped(); // Returns a deep copy with swapped channels
           }

           case CV_8UC4:  // BGRA图
           {
               cv::Mat rgba;
               cv::cvtColor(frame, rgba, cv::COLOR_BGRA2RGBA);
               return QImage(rgba.data, rgba.cols, rgba.rows,
                            static_cast<int>(rgba.step),
                            QImage::Format_RGBA8888).copy();
           }
    default:
        qDebug()<<"Didn't support image type:"<<frame.type();
        break;
    }
    return QImage();
}
void Camera::setProcessEnable(bool enable){
    m_processorEnable = enable;
    if (m_processor){
        m_processor->setProcessEnable(enable);
    }
    qDebug()<<"Camera processing "<<(enable? "Enable":"Disable");
    emit processingToggled(enable);
}
void Camera::setProcessMode(int mode){
    m_processorMode = mode;
    if(m_processor){
        m_processor->setprocessMode(mode);
    }
    qDebug()<<"Camera process mode: "<<mode;
}
bool Camera::isProcessorEnanble(bool enable){
    return m_processorEnable;
}
imageProcessor* Camera::getImageProcessor(){
    return m_processor;
}
int Camera::getProcessingMode(int mode){
    return m_processorMode;
}

#include "camera.h"
#include<QFile>
#include<QDebug>
#include<QProcess>
#include<QStringList>
#include <sys/ioctl.h>
#include <linux/videodev2.h>
#include <fcntl.h>
#include <unistd.h>
#include <QRegularExpression>

// --- RtspWorker Implementation ---
RtspWorker::RtspWorker(QObject* parent) 
    : QThread(parent), m_stop(false), m_running(false), m_writer(nullptr) 
{
}

RtspWorker::~RtspWorker() {
    stop();
    wait();
}

void RtspWorker::pushFrame(const cv::Mat& frame) {
    QMutexLocker locker(&m_mutex);
    if (m_queue.size() > 2) {
        m_queue.dequeue(); // Drop oldest frame if queue is full (latency control)
    }
    m_queue.enqueue(frame.clone()); // Clone is necessary as frame data might change
    m_condition.wakeOne();
}

void RtspWorker::stop() {
    {
        QMutexLocker locker(&m_mutex);
        m_stop = true;
        m_condition.wakeOne();
    }
    wait();
}

void RtspWorker::run() {
    m_running = true;
    
    QString pipeline = QString(
            "appsrc ! "
            "videoconvert ! "
            "video/x-raw,format=I420 ! "
            "x264enc tune=zerolatency speed-preset=ultrafast bitrate=500 key-int-max=15 ! "
            "h264parse ! "
            "rtspclientsink location=rtsp://127.0.0.1:8554/live protocols=tcp latency=0"
        );

    m_writer = new cv::VideoWriter();
    // Note: Size must match the pushed frames. Assuming 320x240 as per original code.
    bool ok = false;
    try {
        ok = m_writer->open(pipeline.toStdString(), cv::CAP_GSTREAMER, 0, 20, cv::Size(320, 240), true);
    } catch (...) {
        ok = false;
    }
    
    if (!ok) {
        qDebug() << "❌ [RtspWorker] RTSP Open Failed!";
        delete m_writer;
        m_writer = nullptr;
        m_running = false;
        return;
    }
    
    qDebug() << "✅ [RtspWorker] RTSP Stream Started!";

    while (true) {
        cv::Mat frame;
        {
            QMutexLocker locker(&m_mutex);
            while (m_queue.isEmpty() && !m_stop) {
                m_condition.wait(&m_mutex);
            }
            if (m_stop) break;
            frame = m_queue.dequeue();
        }

        if (!frame.empty() && m_writer && m_writer->isOpened()) {
            m_writer->write(frame);
        }
    }

    if (m_writer) {
        m_writer->release();
        delete m_writer;
        m_writer = nullptr;
    }
    m_running = false;
    qDebug() << "[RtspWorker] Thread Stopped.";
}
// ---------------------------------

Camera::Camera(QObject *parent)
    : QObject(parent)
    , m_frameCount(0)
    , m_videoCapture(nullptr)
    // , m_timer(new QTimer(this)) // Removed
    , m_mutex(new QMutex(QMutex::Recursive))
    , m_fpsTimer(new QElapsedTimer())
    , image(nullptr)
    , is_Open(false)
    , is_Captureing(false)
    , m_deviceID(-1)
    , m_currentCamera(1)
    , m_processor(new imageProcessor(this))
    , m_processorEnable(true)
    , m_processorMode(2)
    , m_rtspWorker(nullptr)
    , m_isStreaming(false)
{
    qDebug()<<"Camera Module Initing... ";
    
    // Connect processor signals
    connect(m_processor, &imageProcessor::nightModeChanged, this, &Camera::nightModeChanged);
    connect(m_processor, &imageProcessor::laneFitted, this, &Camera::laneFitted);

    // m_timer->setTimerType(Qt::PreciseTimer);
    // connect(m_timer,&QTimer::timeout,this,&Camera::captureFrame);
    // m_timer->start(); // Don't start timer in constructor, wait for startCapture()
    qDebug()<<"Have inited";

}
Camera::~Camera(){
    stopRTSP();
    stopCapture();
    // Ensure thread is stopped before deleting capture
    if (this->thread() && this->thread() != QThread::currentThread()) {
        this->thread()->quit();
        this->thread()->wait();
    }

    if(m_videoCapture) {
        delete m_videoCapture;
        m_videoCapture = nullptr;
    }
    // if(m_timer) { delete m_timer; m_timer = nullptr; } // Removed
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

void Camera::scanCamerasAsync() {
    QList<int> cameras = scanCameras();
    // scanCameras already emits camersFound or cameraError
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
        emit cameraOpened(true);
        return true;
    }
    if(!isCameraExisit(deviceID)){
        emit cameraError(QString("Can not find the /dev/video %1").arg(deviceID));
        emit cameraOpened(false);
        return false;
    }
    // Configure the sensor via media-ctl
    QProcess::execute("media-ctl",
        QStringList() << "-d" << "/dev/media0"
                      << "-V"
                      << "'ov5640 1-003c':0 [fmt:UYVY8_2X8/320x240@1/30]");

    try{
        if (!m_videoCapture) {
            m_videoCapture = new cv::VideoCapture();
        }


        QString pipeline = QString("v4l2src device=/dev/video%1 ! "
                                 "video/x-raw,format=UYVY,width=320,height=240,framerate=30/1 ! "
                                 "appsink sync=false drop=true max-buffers=1").arg(deviceID);
                                 
        qDebug() << "Opening with GStreamer pipeline:" << pipeline;
        
        if (!m_videoCapture->open(pipeline.toStdString(), cv::CAP_GSTREAMER)){
            emit cameraError(QString("Failed to open camera with GStreamer"));
            emit cameraOpened(false);
            return false;
        }

        // No need to set width/height/fourcc manually, the pipeline handles it.
        
        double fps0 = m_videoCapture->get(cv::CAP_PROP_FPS);
    if(fps0<=0.1){
        fps0 =30.0;
    }
    qDebug()<<"Initial camera FPS:"<<fps0;

    if (m_videoCapture->isOpened()){
        configureCameraHardware(deviceID);

    }else{
            emit cameraError("Camera lost after setting parameters");
            m_videoCapture->release();
            emit cameraOpened(false);
            return false;
    }
    is_Open     = true;
    m_deviceID  = deviceID;
    m_currentCamera = deviceID;
    emit cameraOpened(true);
    return true;
    }catch (const std::exception&e){
        emit cameraError(QString("Camer aAbnormal!"));
        if (m_videoCapture){
            delete m_videoCapture;
            m_videoCapture = nullptr;
        }
        emit cameraOpened(false);
        return false;
    }


}


void Camera:: configureCameraHardware(int deviceID){
    QString devPath = QString("/dev/video%1").arg(deviceID);
    
    // List available controls to help identify correct control names
    qDebug() << "--- Available V4L2 Controls ---";
    QProcess::execute("v4l2-ctl", QStringList() << "-d" << devPath << "-l");
    qDebug() << "-------------------------------";

    // The following controls are not supported by your driver (OV5640/IMX7)
    // Commenting them out to remove "unknown control" errors.
    // Check the list above in the output to see what you CAN set.
    // QProcess::execute("v4l2-ctl", QStringList() << "-d" << devPath << "--set-ctrl=white_balance_temperature_auto=1");
    // QProcess::execute("v4l2-ctl", QStringList() << "-d" << devPath << "--set-ctrl=exposure_auto=3");
}

void Camera::closeCamera(int deviceID){
   QMutexLocker locker(m_mutex);
    Q_UNUSED(deviceID);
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
    // m_timer->start(33); // Removed
    is_Captureing = true;
    m_frameCount = 0;
    m_fpsTimer->restart();
    qDebug()<<"Starting to capture...";
    emit status(QString("Capturing.."));
    
    // Start the loop
    QTimer::singleShot(0, this, &Camera::captureFrame);
}
void Camera::stopCapture(){
    QMutexLocker locker(m_mutex);
    if (is_Captureing){
        // m_timer->stop(); // Removed
        is_Captureing = false;
        if (m_fpsTimer->elapsed()>0){
            int fps = m_frameCount*1000/m_fpsTimer->elapsed();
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
    // QMutexLocker locker(m_mutex); // Don't lock for the whole duration if possible, but here we need it for is_Captureing check
    // Actually, locking m_mutex here might block stopCapture?
    // Let's use a smaller scope or check atomic bool.
    // But m_mutex is recursive, so it's fine if called from same thread.
    // However, stopCapture is called from another thread (Widget).
    
    bool capturing = false;
    {
        QMutexLocker locker(m_mutex);
        capturing = is_Captureing;
    }
    
    if (!capturing) return;

    if (!isOpen()||!m_videoCapture){
//        qDebug()<<"The camera is close status, please open the camera";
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
            if (!m_isStreaming){
                initRTSP();
            }
            if (m_rtspWorker && m_rtspWorker->isRunning()){
                if(processedFrame.channels()==1)
                {
                    cv::Mat colorFrame;
                    cv::cvtColor(processedFrame, colorFrame, cv::COLOR_GRAY2BGR);
                    m_rtspWorker->pushFrame(colorFrame); // Clone happens inside pushFrame
                }else{
                    m_rtspWorker->pushFrame(processedFrame); // Clone happens inside pushFrame
                }

            }
            if (m_processorEnable){
                std::string statusText;
                switch (m_processorMode) {
                case 0:
                    statusText = QStringLiteral("Mode: No Processing").toStdString();
                    break;
                case 1:
                    statusText = QStringLiteral("Mode: Basic").toStdString();
                    break;
                case 2:
                    statusText = QStringLiteral("Mode: Hough").toStdString();
                    break;
                case 3:
                    statusText = QStringLiteral("Mode: Projection").toStdString();
                    break;
                default:
                    statusText = QStringLiteral("Mode: Projection").toStdString();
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
            // 【优化3】在 Camera 线程中做缩放，减轻 UI 线程负担
            // 假设 UI 显示区域约为 320x240 (QVGA)
            QImage scaledImage = image.scaled(320, 240, Qt::KeepAspectRatio, Qt::FastTransformation);
            emit newFrame(scaledImage); // Emit the signal!
            m_frameCount++;
            if (m_fpsTimer->elapsed()>=1000){
                int fps = m_frameCount*1000/m_fpsTimer->elapsed(); // Fix calculation order
                qDebug_camera()<<"Capturing, the average fps is :"<<fps;
                qDebug_camera()<<"Process Mode: "<<m_processorMode
                       <<"Process Enable";

                // qDebug()<<"Now thefps is :"<<fps;
                m_frameCount = 0;
                m_fpsTimer->restart();
            }
        }
    }
    
    // Schedule next frame
    {
        QMutexLocker locker(m_mutex);
        if (is_Captureing) {
             QTimer::singleShot(0, this, &Camera::captureFrame);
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
    {
        // If it's a small mask (ROI), use Indexed8 for pseudo-color
        if (frame.rows == 60 && frame.cols == 320) {
            QImage img(frame.data, frame.cols, frame.rows, static_cast<int>(frame.step), QImage::Format_Indexed8);
            // Create a yellow gradient color table
            QVector<QRgb> colorTable;
            for (int i = 0; i < 256; ++i) {
                colorTable.append(qRgb(i, i, 0)); // Yellow gradient
            }
            img.setColorTable(colorTable);
            return img.copy(); // 必须 copy，因为 frame 是局部变量
        }
        return QImage(frame.data,frame.cols,frame.rows,static_cast<int>(frame.step),
                      QImage::Format_Grayscale8).copy(); // 必须 copy
    }
        break;
    case CV_8UC2: // UYVY (YUV422) - 2 bytes per pixel
        {
            cv::Mat rgb;
            cv::cvtColor(frame, rgb, cv::COLOR_YUV2RGB_UYVY);
            return QImage(rgb.data, rgb.cols, rgb.rows,
                          static_cast<int>(rgb.step),
                          QImage::Format_RGB888).copy(); // 必须 copy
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
    Q_UNUSED(enable);
    return m_processorEnable;
}
imageProcessor* Camera::getImageProcessor(){
    return m_processor;
}
int Camera::getProcessingMode(int mode){
    Q_UNUSED(mode);
    return m_processorMode;
}
void Camera::initRTSP(){
    if(m_rtspWorker)
        return;
    qDebug()<<"[RTSP] initailizing Streamer (Async)...";

    m_rtspWorker = new RtspWorker(this);
    m_rtspWorker->start();
    m_isStreaming = true;
    
    qDebug() << "==========================================================";
    qDebug() << "✅ RTSP Worker Started!";
    qDebug() << "📡 Watch URL on PC: rtsp://<Board_IP>:8554/live";
    qDebug() << "==========================================================";
}
void Camera::stopRTSP(){
    if(m_rtspWorker){
        m_rtspWorker->stop();
        delete m_rtspWorker;
        m_rtspWorker = nullptr;
        m_isStreaming = false;
        qDebug() << "[RTSP] Worker Stopped.";
    }
}

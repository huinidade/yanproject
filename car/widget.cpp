#include "widget.h"
#include <QDateTime>
#include <QDebug>
#include <QVBoxLayout>
#include <QLabel>

Widget::Widget(QWidget *parent)
    : QWidget(parent)
    , camera(new Camera(this))
    , timer(new QTimer(this))
    , statusLabel(new QLabel(this))
    , frameCount(0)
{
    // 调试信息
    qDebug() << "Widget constructed at" 
             << QDateTime::currentDateTime().toString(Qt::ISODate);
    
    // 初始化界面
    initLayout();
    
    // 打开摄像头
    if (camera->openCamera(0)) {  // 通常是 /dev/video0
        statusLabel->setText("Camera started 640x480");
        qDebug() << "Camera opened successfully";
    } else if (camera->openCamera(1)) {  // 尝试 /dev/video1
        statusLabel->setText("Camera started (device 1)");
        qDebug() << "Camera opened on device 1";
    } else {
        statusLabel->setText("Camera failed to open");
        qDebug() << "Camera failed to open";
    }
    
    // 连接定时器和捕获函数
    connect(timer, &QTimer::timeout, this, &Widget::captureFrame);
    timer->start(33);  // 约30 FPS
}

Widget::~Widget()
{
    // 停止定时器
    timer->stop();
    
    qDebug() << "Widget destroyed, frame count:" << frameCount;
}

void Widget::initLayout()
{
    // 设置状态标签
    statusLabel->setAlignment(Qt::AlignCenter);
    statusLabel->setText("Initializing camera...");
    
    // 创建布局
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(statusLabel);
    
    // 设置窗口大小
    resize(800, 600);
    setWindowTitle("Camera Test");
}

void Widget::captureFrame()
{
    // 检查摄像头是否打开
    if (!camera || !camera->isOpened()) {
        qDebug() << "Camera is not opened";
        return;
    }
    
    // 抓取帧
    cv::Mat frame = camera->grabFame();
    
    if (!frame.empty()) {
        ++frameCount;
        
        // 更新界面
        QString text = QString("Frames: %1 | Size: %2x%3")
                          .arg(frameCount)
                          .arg(frame.cols)
                          .arg(frame.rows);
        statusLabel->setText(text);
        
        // 定期输出调试信息
        if (frameCount % 30 == 0) {  // 每30帧输出一次
            qDebug().noquote() << QDateTime::currentDateTime().toString("hh:mm:ss.zzz")
                               << "Frame" << frameCount
                               << "size:" << frame.cols << "x" << frame.rows;
        }
    } else {
        statusLabel->setText("Waiting for frame...");
        qDebug() << "Empty frame received";
    }
}
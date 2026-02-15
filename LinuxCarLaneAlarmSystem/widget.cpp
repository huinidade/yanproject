#include "widget.h"
#include <QDebug>
#include<QGuiApplication>
#include <QPen>
#include<QClipboard>
#include <QString>
#include <QMessageBox>
#include<QGroupBox>
#include <QProcess>
#include <QStringList>
//test
#include<QPainter>
#include <QPixmap>
// QFileDialog 在开发板上可能导致卡顿/闪屏，已注释掉以避免问题
// #include <QFileDialog>
#include <QDir>
#include <QTimer>
Widget::Widget(QWidget *parent)//构造函数
    : QWidget(parent)
    ,load_button(nullptr)
    ,clear_button(nullptr)
    ,m_screen(nullptr)
    ,m_imageLabel(nullptr)
    ,m_currentImage(nullptr)
    ,m_camera(nullptr)
    ,m_cameraCombox(nullptr)
    ,m_scanCamera_button(nullptr)//调用父类的构造函数
    ,currentFPS(0)
    ,startButton(nullptr)
    ,stopButton(nullptr)
    ,pfsCount(0)
    ,m_processingCheckBox(nullptr)
    ,m_processingModeComboBox(nullptr)
    ,m_settingsButton(nullptr)
    ,m_modeLabel(nullptr)
    ,m_settingsDialog(nullptr)


{
    setWindowTitle("Lane_Detect_System");
    m_screen = QGuiApplication::primaryScreen();
    m_rect = m_screen->geometry();
    int windowWidth  = m_rect.width();
    int windowHeight  = m_rect.height();
    resize(windowWidth,windowHeight);

    // Initialize Thread
    m_cameraThread = new QThread(this);
    m_camera = new Camera(); // No parent, will move to thread
    m_camera->moveToThread(m_cameraThread);
    
    connect(m_cameraThread, &QThread::finished, m_camera, &QObject::deleteLater);
    connect(this, &Widget::sigStartCapture, m_camera, &Camera::startCapture);
    connect(this, &Widget::sigStopCapture, m_camera, &Camera::stopCapture);
    connect(this, &Widget::sigScanCameras, m_camera, &Camera::scanCamerasAsync);
    connect(this, &Widget::sigOpenCamera, m_camera, &Camera::openCamera);

    connect(m_camera,&Camera::camersFound,this,&Widget::onCamerasFound);
    connect(m_camera,&Camera::cameraError,this ,&Widget::onCamerasError);
    connect(m_camera,&Camera::cameraOpened,this,&Widget::onCameraOpened);
    connect(m_camera,&Camera::status,this,&Widget::onCameraStatus);
    connect(m_camera,&Camera::newFrame,this,&Widget::onNewframe);
    connect(m_camera, &Camera::laneFitted, this, &Widget::onLaneFitted, Qt::QueuedConnection);
//process image
    // connect(m_camera,&Camera::processingToggled,this,&Widget::onProcessingToggled); // Removed to prevent signal loop
    connect(m_camera,&Camera::processingModeChanged,this,&Widget::onProcessingChangeMode);
    connect(m_camera, &Camera::nightModeChanged, this, &Widget::onNightModeChanged);


    m_cameraThread->start(); // Start the thread

    setupUI();
    setupProcessingControls();
    initSetingsDialog();

    QTimer ::singleShot( 100,this,&Widget::loadTestImage);
    fpsTimer.start();
    qDebug()<<"Camera Widget sucess!";

}

void Widget::setupUI(){
    // 1. 设置整体样式 (Dark Theme)
    this->setStyleSheet(
        "QWidget { background-color: #2d2d2d; color: #f0f0f0; font-family: 'DejaVu Sans'; font-size: 14px; }"
        "QPushButton { background-color: #007acc; border: none; border-radius: 6px; padding: 8px 16px; color: white; font-weight: bold; min-height: 30px; }"
        "QPushButton:pressed { background-color: #005c99; }"
        "QPushButton:disabled { background-color: #4d4d4d; color: #a0a0a0; }"
        "QComboBox { background-color: #3d3d3d; border: 1px solid #555; border-radius: 4px; padding: 5px; min-height: 30px; }"
        "QComboBox::drop-down { border: none; }"
        "QComboBox QAbstractItemView { background-color: #3d3d3d; selection-background-color: #007acc; }"
        "QLabel { font-weight: bold; }"
        "QLabel#ImageLabel { border: 2px solid #444; background-color: #000; border-radius: 4px; }"
    );

    // 2. 主布局
    main_layout = new QHBoxLayout(this);
    main_layout->setContentsMargins(20, 20, 20, 20);
    main_layout->setSpacing(20);

    // --- 左侧：图像显示区域 ---
    imgage_status_layout = new QVBoxLayout();
    imgage_status_layout->setSpacing(10);

    // 图像标签
    m_imageLabel = new QLabel("No Signal");
    m_imageLabel->setObjectName("ImageLabel"); // 用于样式表定位
    m_imageLabel->setAlignment(Qt::AlignCenter);
    

    // m_imageLabel->setFixedSize(240, 180); 
    m_imageLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_imageLabel->setMinimumSize(320, 240);

    // 防止闪烁设置
    m_imageLabel->setAttribute(Qt::WA_OpaquePaintEvent);
    m_imageLabel->setAttribute(Qt::WA_NoSystemBackground);
    m_imageLabel->installEventFilter(this);

    // 状态栏
    statusLayout = new QHBoxLayout();
    statusLabel = new QLabel("Status: Ready");
    statusLabel->setStyleSheet("color: #00ff00;"); // 绿色状态文字
    fpsLabel = new QLabel("FPS: 0");
    fpsLabel->setStyleSheet("color: #ffff00;");    // 黄色FPS文字
    
    statusLayout->addWidget(statusLabel);
    statusLayout->addStretch();
    statusLayout->addWidget(fpsLabel);

    // Night Mode Indicator
    QLabel *nightModeLabel = new QLabel("Night Mode");
    nightModeLabel->setObjectName("NightModeLabel");
    nightModeLabel->setStyleSheet("color: gray; background-color: transparent; padding: 2px; border-radius: 4px;");
    nightModeLabel->setVisible(false); // Hidden by default
    statusLayout->insertWidget(1, nightModeLabel); // Insert after statusLabel

    // 将图像居中放置
    // imgage_status_layout->addStretch(); // Removed to allow image to expand
    imgage_status_layout->addWidget(m_imageLabel, 1); // Stretch factor 1, fill width
    imgage_status_layout->addLayout(statusLayout);
    // imgage_status_layout->addStretch(); // Removed to allow adding processing controls below

    // --- 右侧：控制面板 ---
    main_contrl_layout = new QVBoxLayout();
    main_contrl_layout->setSpacing(15);
    main_contrl_layout->setContentsMargins(10, 10, 10, 10);

    // 标题
    QLabel *titleLabel = new QLabel("Control Panel");
    titleLabel->setStyleSheet("font-size: 18px; color: #00aaff; margin-bottom: 10px;");
    titleLabel->setAlignment(Qt::AlignCenter);

    // 摄像头选择
    m_cameraLabel = new QLabel("Select Camera:");
    m_cameraCombox = new QComboBox();
    m_cameraCombox->addItem("Select Camera", -1);

    m_scanCamera_button = new QPushButton("Scan Cameras");
    connect(m_scanCamera_button, &QPushButton::clicked, this, &Widget::onScanCamerasClicked);

    // 操作按钮
    startButton = new QPushButton("Start Capture");
    startButton->setStyleSheet("background-color: #28a745;"); // 绿色开始按钮
    connect(startButton, &QPushButton::clicked, this, &Widget::onStartCameraCliked);

    stopButton = new QPushButton("Stop Capture");
    stopButton->setStyleSheet("background-color: #dc3545;"); // 红色停止按钮
    connect(stopButton, &QPushButton::clicked, this, &Widget::onStopCameraCliked);

    // 其他功能
    clear_button = new QPushButton("Clear Display");
    connect(clear_button, &QPushButton::clicked, [this]{
        m_imageLabel->clear();
        m_imageLabel->setText("Cleared");
        m_currentImage = QImage();
        updateCachedPixmap();
        m_imageLabel->update();
    });

    load_button = new QPushButton("Load Image (Disabled)");
    load_button->setEnabled(false);
    connect(load_button, &QPushButton::clicked, this, &Widget::onLoadImageClicked);

    // 添加到右侧布局
    main_contrl_layout->addStretch();
    main_contrl_layout->addWidget(titleLabel);
    main_contrl_layout->addWidget(m_cameraLabel);
    main_contrl_layout->addWidget(m_cameraCombox);
    main_contrl_layout->addWidget(m_scanCamera_button);
    main_contrl_layout->addSpacing(20);
    main_contrl_layout->addWidget(startButton);
    main_contrl_layout->addWidget(stopButton);
    main_contrl_layout->addSpacing(20);
    main_contrl_layout->addWidget(clear_button);
    main_contrl_layout->addWidget(load_button);
    // main_contrl_layout->addStretch(); // Moved to setupProcessingControls to allow adding more widgets

    // 组合主布局
    main_layout->addLayout(imgage_status_layout, 2); // 左侧占 2/3
    main_layout->addLayout(main_contrl_layout, 1);   // 右侧占 1/3
    
    setLayout(main_layout);
}
void Widget::loadTestImage(){
    QImage testImage(400,300,QImage::Format_RGB32);
    for (int y = 0; y < testImage.height(); ++y) {
        for (int x = 0; x < testImage.width(); ++x) {
            int r = x * 255 / testImage.width();
            int g = y * 255 / testImage.height();
            int b = (x + y) * 255 / (testImage.width() + testImage.height());
            testImage.setPixel(x, y, qRgb(r, g, b));
        }
    }
    QPainter painter(&testImage);
    painter.setPen(QPen(Qt::white,3));
    painter.drawLine(100,250,300,150);

    m_currentImage = testImage;
    updateCachedPixmap(); // 更新缓存
    m_imageLabel->update();
}
void Widget::onLoadImageClicked(){
    // 已禁用 QFileDialog 以防止开发板闪屏/卡顿。
    // 如果需要在桌面环境启用，请取消上方 include 注释并恢复原实现。
    qDebug() << "onLoadImageClicked: QFileDialog is disabled on this build.";
}

void Widget::updateCachedPixmap() {
    if (m_currentImage.isNull() || m_imageLabel->size().isEmpty()) {
        m_cachedPixmap = QPixmap();
        return;
    }

    // 预先缩放并转换为 Pixmap，避免在 paintEvent 中进行昂贵操作
    // Use FastTransformation for performance
    // QImage scaled = m_currentImage.scaled(m_imageLabel->size(), Qt::KeepAspectRatio, Qt::FastTransformation);
    // m_cachedPixmap = QPixmap::fromImage(scaled);
    
    // 【优化3】Camera 线程已经缩放好了，直接转 Pixmap
    m_cachedPixmap = QPixmap::fromImage(m_currentImage);
}

bool Widget::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_imageLabel) {
        if (event->type() == QEvent::Paint) {
            QPainter painter(m_imageLabel);
            // 使用 Source 模式，直接覆盖像素
            painter.setCompositionMode(QPainter::CompositionMode_Source);

            // 绘制黑色背景
            painter.fillRect(m_imageLabel->rect(), Qt::black);

            if (!m_cachedPixmap.isNull()) {
                // 计算居中位置
                int x = (m_imageLabel->width() - m_cachedPixmap.width()) / 2;
                int y = (m_imageLabel->height() - m_cachedPixmap.height()) / 2;
                painter.drawPixmap(x, y, m_cachedPixmap);
            } else {
                // 绘制提示文字
                painter.setPen(Qt::white);
                painter.drawText(m_imageLabel->rect(), Qt::AlignCenter, m_imageLabel->text());
            }
            return true; // 阻止默认处理
        } else if (event->type() == QEvent::Resize) {
            updateCachedPixmap(); // 窗口大小改变时更新缓存
        }
    }
    return QWidget::eventFilter(watched, event);
}

void Widget:: onScanCamerasClicked(){
    qDebug()<<"Scanning the cameras...";
    m_scanCamera_button->setEnabled(false);
    m_scanCamera_button->setText("Scanning...");

    m_cameraCombox->clear();
    m_cameraCombox->addItem("Please select a camera",-1);

    emit sigScanCameras(); // Async call
}

void Widget:: onCamerasFound(const QList<int> &cameraList){
    qDebug()<<"Detected cameras list ,number:"<<cameraList.size();
    
    for (int cameraID : cameraList) {
        m_cameraCombox->addItem(QString("Camera %1").arg(cameraID),cameraID);
    }
    m_scanCamera_button->setEnabled(true);
    m_scanCamera_button->setText("Scan Cameras");

    if(cameraList.size()>0){
        int defaultIndex = 1; // Default to the first camera found (index 1 in combobox)
        
        // Try to find Camera 1 specifically
        for(int i=0; i<cameraList.size(); i++) {
            if(cameraList[i] == 1) {
                int comboIndex = m_cameraCombox->findData(1);
                if(comboIndex != -1) {
                    defaultIndex = comboIndex;
                    qDebug() << "Found Camera 1, setting as default.";
                }
                break;
            }
        }
        
        m_cameraCombox->setCurrentIndex(defaultIndex);
        qDebug()<<"Initing the camera:"<<m_cameraCombox->currentData().toInt();

    }
}
void Widget:: onCamerasError(const QString &message){
    QMessageBox::warning(this,"Camera Error",message);
    qDebug()<<"The cameras error!"<<message;
}
void Widget:: onStartCameraCliked(){
    int cameraID = m_cameraCombox->currentData().toInt();
    if (cameraID==-1){
        QMessageBox::warning(this,"Warning!","Please select the right camera!");
        return;
    }
    qDebug()<<"Trying to open the camera";

    // Ensure any previous session is closed before configuring hardware
    // This prevents "Device busy" errors if the camera was left open.
    // QMetaObject::invokeMethod(m_camera, "closeCamera", Qt::BlockingQueuedConnection, Q_ARG(int, cameraID)); // Removed blocking call

    startButton->setEnabled(false); // Disable button while opening
    emit sigOpenCamera(cameraID); // Async call
}

void Widget::onCameraOpened(bool success) {
    startButton->setEnabled(true);
    if (!success){
        QMessageBox::warning(this,"Warning!","Please checkout the camera status!");
        return;
    }
    
    // Emit signal to start capture in the worker thread
    emit sigStartCapture();
    
    int cameraID = m_cameraCombox->currentData().toInt();
    statusLabel->setText(QString("Status: Previewing the camera%1").arg(cameraID));
}
void Widget:: onStopCameraCliked(){
    // Emit signal to stop capture in the worker thread
    emit sigStopCapture();

    statusLabel->setText(QString("Status: stop"));
    qDebug()<<"Camera preview stop";

}
void Widget:: updateButtonStates(bool capturing){
    startButton->setEnabled(!capturing);
    stopButton->setEnabled(!capturing);
    m_cameraCombox->setEnabled(!capturing);
    m_scanCamera_button->setEnabled(!capturing);
}
void Widget:: onCameraStatus(const QString &message){
    statusLabel->setText("Status:"+message);
    qDebug()<<"Camera status: "<<message;
}
void Widget::updateImageDisplay()
{
    if(!m_currentImage.isNull())
    {
        QPixmap pixmap = QPixmap::fromImage(m_currentImage);
        pixmap = pixmap.scaled(m_imageLabel->size(),
                               Qt::KeepAspectRatio,
                               Qt::SmoothTransformation);
        m_imageLabel->setPixmap(pixmap);
    }
}
void Widget:: onNewframe(const QImage&frame){
    if(!frame.isNull()){
        m_currentImage = frame;
        // updateImageDisplay(); // Removed: conflicts with eventFilter
        updateCachedPixmap();    // Update the cached pixmap for the event filter
        m_imageLabel->update();  // Trigger a repaint
        
        m_fpsAcc++;
        if (!m_statsTimer.isActive())
            m_statsTimer.start(1000, this);   // 1 s 定时器
    }

}

void Widget::setupProcessingControls()
{
    // Create a group box for processing controls to organize them nicely
    QGroupBox *processingGroup = new QGroupBox("Image Processing");
    processingGroup->setStyleSheet(
        "QGroupBox { border: 1px solid #555; border-radius: 6px; margin-top: 10px; padding-top: 10px; font-weight: bold; color: #00aaff; }"
        "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top center; padding: 0 5px; }"
    );
    
    QVBoxLayout *groupLayout = new QVBoxLayout(processingGroup);
    groupLayout->setSpacing(10);

    // 1. Enable Checkbox row
    QHBoxLayout *enableLayout = new QHBoxLayout();
    m_processingCheckBox = new QCheckBox("Enable Processing");
    m_processingCheckBox->setChecked(true); // Default to enabled
    m_processingCheckBox->setStyleSheet("QCheckBox { color: #f0f0f0; }");
    connect(m_processingCheckBox, &QCheckBox::toggled, this, &Widget::onProcessingToggled);
    
    m_statusLabel = new QLabel("ENABLED");
    m_statusLabel->setStyleSheet("color: #00ff00; font-weight: bold;");
    m_statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    
    enableLayout->addWidget(m_processingCheckBox);
    enableLayout->addStretch();
    enableLayout->addWidget(m_statusLabel);

    // 2. Mode Selection row
    QHBoxLayout *modeLayout = new QHBoxLayout();
    m_modeLabel = new QLabel("Mode:");
    m_processingModeComboBox = new QComboBox();
    m_processingModeComboBox->addItem("No Processing", 0);
    m_processingModeComboBox->addItem("Basic Edge", 1);
    m_processingModeComboBox->addItem("Hough Transform", 2);
    m_processingModeComboBox->addItem("Projection Method", 3); // Add Projection Mode
    m_processingModeComboBox->setCurrentIndex(3); // Default to Projection
    connect(m_processingModeComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &Widget::onProcessingChangeMode);
    
    modeLayout->addWidget(m_modeLabel);
    modeLayout->addWidget(m_processingModeComboBox, 1);

    // 3. Settings Button
    m_settingsButton = new QPushButton("Settings");
    m_settingsButton->setToolTip("Adjust Processing Parameters");
    m_settingsButton->setStyleSheet("background-color: #17a2b8;"); // Cyan/Teal color
    connect(m_settingsButton, &QPushButton::clicked, this, &Widget::onSetingButtonCliked);

    // Add rows to group layout
    groupLayout->addLayout(enableLayout);
    groupLayout->addLayout(modeLayout);
    groupLayout->addWidget(m_settingsButton);

    // Add the group box to the image status layout (under the image)
    if (imgage_status_layout) {
        imgage_status_layout->addSpacing(20);
        imgage_status_layout->addWidget(processingGroup);
        imgage_status_layout->addStretch(); // Add stretch at the bottom to center the content vertically
    }
    
    qDebug() << "Processing UI setup complete";
}

void Widget::onSetingButtonCliked()
{
    if (m_settingsDialog) {
        m_settingsDialog->show();
        m_settingsDialog->raise();
        m_settingsDialog->activateWindow();
    }
}

void Widget::onProcessingToggled(bool checked){
    if(m_camera){
        m_camera->setProcessEnable(checked);
        m_processingModeComboBox->setEnabled(checked);
        m_settingsButton->setEnabled(checked);
    }
    QString status = checked ?"ENABLED":"DISABLED";
    m_statusLabel->setText(status);
}

void Widget::onProcessingChangeMode(int index){
    int mode = m_processingModeComboBox->itemData(index).toInt();
    if (m_camera){
        m_camera->setProcessMode(mode);
    }
    QString modeName= m_processingModeComboBox->itemText(index);
    m_statusLabel->setText("Status Mode: "+modeName);
}
void Widget::initSetingsDialog(){
    m_settingsDialog = new QDialog(this);
    m_settingsDialog->setWindowTitle("Detection Settings");
    m_settingsDialog->setFixedSize(400,300);
    m_settingsDialog->setModal(false);
    QVBoxLayout *dialogLayout = new QVBoxLayout(m_settingsDialog);

//canny
    QGroupBox *cannyLowGroup = new QGroupBox("Canny Low Threshold (50-200)");
    QVBoxLayout *cannyLowLayout = new QVBoxLayout();

    m_cannyLowSlider = new QSlider(Qt::Horizontal);
    m_cannyLowSlider->setRange(50,200);
    m_cannyLowSlider->setTickPosition(QSlider::TicksBelow);
    m_cannyLowSlider->setTickInterval(5);
    m_cannyLowValueLabel = new QLabel("50");
    m_cannyLowValueLabel->setAlignment(Qt::AlignCenter);
    cannyLowLayout->addWidget(m_cannyLowSlider);
    cannyLowLayout->addWidget(m_cannyLowValueLabel);
    cannyLowGroup->setLayout(cannyLowLayout);
    QGroupBox *cannyHighGroup = new QGroupBox("Canny High Threshold (100-300)");
    QVBoxLayout *cannyHighLayout = new QVBoxLayout();

    m_cannyHighSlider = new QSlider(Qt::Horizontal);
    m_cannyHighSlider->setRange(100, 300);
    m_cannyHighSlider->setValue(150);
    m_cannyHighSlider->setTickPosition(QSlider::TicksBelow);
    m_cannyHighSlider->setTickInterval(10);

    m_cannyHighValueLabel = new QLabel("150");
    m_cannyHighValueLabel->setAlignment(Qt::AlignCenter);

    cannyHighLayout->addWidget(m_cannyHighSlider);
    cannyHighLayout->addWidget(m_cannyHighValueLabel);
    cannyHighGroup->setLayout(cannyHighLayout);
    // 霍夫变换阈值设置
    QGroupBox *houghGroup = new QGroupBox("Hough Threshold (20-200)");
    QVBoxLayout *houghLayout = new QVBoxLayout();

    m_houghSlider = new QSlider(Qt::Horizontal);
    m_houghSlider->setRange(20, 200);
    m_houghSlider->setValue(50);
    m_houghSlider->setTickPosition(QSlider::TicksBelow);
    m_houghSlider->setTickInterval(20);

    m_houghValueLabel = new QLabel("50");
    m_houghValueLabel->setAlignment(Qt::AlignCenter);

    houghLayout->addWidget(m_houghSlider);
    houghLayout->addWidget(m_houghValueLabel);
    houghGroup->setLayout(houghLayout);

    // 按钮
    QHBoxLayout *buttonLayout = new QHBoxLayout();
    QPushButton *closeButton = new QPushButton("Close");
    QPushButton *resetButton = new QPushButton("Reset Default");

    buttonLayout->addStretch();
    buttonLayout->addWidget(resetButton);
    buttonLayout->addWidget(closeButton);

    // 添加所有控件到对话框布局
    dialogLayout->addWidget(cannyLowGroup);
    dialogLayout->addWidget(cannyHighGroup);
    dialogLayout->addWidget(houghGroup);
    dialogLayout->addLayout(buttonLayout);

    connect(m_cannyLowSlider, &QSlider::valueChanged,
            this, &Widget::onCannyLowSliderChanged);
    connect(m_cannyHighSlider, &QSlider::valueChanged,
            this, &Widget::onCannyHighSliderChanged);
    connect(m_houghSlider, &QSlider::valueChanged,
            this, &Widget::onHoughSliderChanged);
    connect(closeButton, &QPushButton::clicked,
            m_settingsDialog, &QDialog::close);
    connect(resetButton, &QPushButton::clicked, [this]() {
        m_cannyLowSlider->setValue(50);
        m_cannyHighSlider->setValue(150);
        m_houghSlider->setValue(50);
    });
    connect(m_settingsDialog, &QDialog::finished,
            this, &Widget::onSettingsDialogClosed);

    qDebug() << "Settings dialog initialized";


}

void Widget::onCannyLowSliderChanged(int value)
{
    m_cannyLowValueLabel->setText(QString::number(value));

    if (m_camera && m_camera->getImageProcessor()) {
        int cannyHigh = m_cannyHighSlider->value();
        if (value < cannyHigh) {
            m_camera->getImageProcessor()->setCannyThresholds(value, cannyHigh);
        }
    }
}

void Widget::onCannyHighSliderChanged(int value)
{
    m_cannyHighValueLabel->setText(QString::number(value));

    if (m_camera && m_camera->getImageProcessor()) {
        int cannyLow = m_cannyLowSlider->value();
        if (cannyLow < value) {
            m_camera->getImageProcessor()->setCannyThresholds(cannyLow, value);
        }
    }
}

void Widget::onHoughSliderChanged(int value)
{
    m_houghValueLabel->setText(QString::number(value));

    if (m_camera && m_camera->getImageProcessor()) {
        m_camera->getImageProcessor()->setHoughThresholds(value);
    }
}

void Widget::onSettingsDialogClosed()
{
    qDebug() << "SETTINGS DONE";
}

Widget::~Widget()
{
    // Stop thread safely
    if(m_cameraThread->isRunning()) {
        emit sigStopCapture();
        m_cameraThread->quit();
        m_cameraThread->wait();
    }
    // m_camera is deleted by deleteLater when thread finishes
    // delete m_camera; // Don't delete manually if using deleteLater
    delete m_cameraThread;
    qDebug()<<"destroyed!";
}

void Widget::onBrightnessDetected(double value){
    // Brightness handling is now done in imageProcessor
    Q_UNUSED(value);
}

void Widget::onNightModeChanged(bool isNight) {
    QLabel *nightLabel = findChild<QLabel*>("NightModeLabel");
    if (nightLabel) {
        nightLabel->setVisible(isNight);
        if (isNight) {
            nightLabel->setText("Night Mode ON");
            nightLabel->setStyleSheet("color: #ffaa00; background-color: #333; padding: 4px; border: 1px solid #ffaa00; border-radius: 4px; font-weight: bold;");
        }
    }
}

void Widget::onLaneFitted(const LaneLine& left, const LaneLine& right, double offset) {
    if (statusLabel) {
        if (left.valid && right.valid) {
            if (std::abs(offset) > 0.3) {
                statusLabel->setText(QString("WARNING: Offset %1 m").arg(offset, 0, 'f', 2));
                statusLabel->setStyleSheet("color: #ff0000; font-weight: bold; font-size: 16px;");
            } else {
                statusLabel->setText(QString("Offset: %1 m").arg(offset, 0, 'f', 2));
                statusLabel->setStyleSheet("color: #00ff00; font-weight: bold;");
            }
        } else {
            statusLabel->setText("Lanes not detected");
            statusLabel->setStyleSheet("color: #ff4444; font-weight: bold;");
        }
    }
}

void Widget::controlLight(bool on) {
    // Deprecated: LED control is handled by imageProcessor
    Q_UNUSED(on);
}
void Widget::timerEvent(QTimerEvent *e)
{
    if (e->timerId() == m_statsTimer.timerId()) {
        fpsLabel->setText(QString("FPS: %1").arg(m_fpsAcc));
        m_fpsAcc = 0;
    }
}

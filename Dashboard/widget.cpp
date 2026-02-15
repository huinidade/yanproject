#include "widget.h"
#include <QApplication>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QPainter>
#include <QDebug>
#include "can_thread.h"

Widget::Widget(QWidget *parent)
    : QWidget(parent)
{
    /* 1. Global Style (Dark Modern Theme) */
    this->setStyleSheet(
        "QWidget { background-color: #121212; font-family: Sans-serif; }"
        "QFrame#Card { background-color: #1E1E1E; border-radius: 12px; border: 1px solid #333333; }"
        "QLabel#Header { color: #E0E0E0; font-size: 26px; font-weight: bold; letter-spacing: 1px; }"
        "QLabel#CardTitle { color: #888888; font-size: 14px; font-weight: bold; text-transform: uppercase; padding-bottom: 5px; border-bottom: 1px solid #333; margin-bottom: 10px; }"
        "QLabel#ValueLabel { color: #FFFFFF; font-size: 22px; }"
    );
    this->resize(800, 480);

    /* 2. Main Layout */
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(20, 20, 20, 20);
    mainLayout->setSpacing(20);

    /* --- Header --- */
    QHBoxLayout *headerLayout = new QHBoxLayout();
    
    lblTitle = new QLabel("VEHICLE GATEWAY DASHBOARD", this);
    lblTitle->setObjectName("Header");
    lblTitle->setAlignment(Qt::AlignCenter);
    
    lblHeadlampIcon = new QLabel(this);
    lblHeadlampIcon->setFixedSize(40, 40);
    lblHeadlampIcon->setStyleSheet("background-color: #333; border-radius: 20px; border: 2px solid #555;");
    
    headerLayout->addWidget(lblTitle, 1);
    headerLayout->addWidget(lblHeadlampIcon);
    
    mainLayout->addLayout(headerLayout);

    /* --- Content Area (Horizontal) --- */
    QHBoxLayout *contentLayout = new QHBoxLayout();
    contentLayout->setSpacing(20);
    mainLayout->addLayout(contentLayout, 1);

    /* === Card 1: Motion Sensors === */
    QFrame *motionCard = new QFrame(this);
    motionCard->setObjectName("Card");
    QVBoxLayout *motionLayout = new QVBoxLayout(motionCard);
    motionLayout->setContentsMargins(20, 20, 20, 20);

    QLabel *lblMotionTitle = new QLabel("IMU SENSORS (ICM-20608)", this);
    lblMotionTitle->setObjectName("CardTitle");
    motionLayout->addWidget(lblMotionTitle);

    // Grid for 6-axis data
    QGridLayout *imuGrid = new QGridLayout();
    imuGrid->setSpacing(10); // Reduced spacing

    // Headers
    QLabel *hd1 = new QLabel("ACCELEROMETER", this); hd1->setStyleSheet("color:#4CAF50; font-weight:bold; font-size: 14px; margin-bottom:5px;");
    QLabel *hd2 = new QLabel("GYROSCOPE", this);     hd2->setStyleSheet("color:#2196F3; font-weight:bold; font-size: 14px; margin-bottom:5px;");
    imuGrid->addWidget(hd1, 0, 0);
    imuGrid->addWidget(hd2, 0, 1);

    // Init Labels (Smaller font)
    lblAccelX = new QLabel("X: 0.00 g", this); lblAccelX->setObjectName("ValueLabel"); lblAccelX->setStyleSheet("font-size: 18px; color: white;");
    lblAccelY = new QLabel("Y: 0.00 g", this); lblAccelY->setObjectName("ValueLabel"); lblAccelY->setStyleSheet("font-size: 18px; color: white;");
    lblAccelZ = new QLabel("Z: 1.00 g", this); lblAccelZ->setObjectName("ValueLabel"); lblAccelZ->setStyleSheet("font-size: 18px; color: white;");

    lblGyroX  = new QLabel("X: 0.0 dps", this); lblGyroX->setObjectName("ValueLabel"); lblGyroX->setStyleSheet("font-size: 18px; color: white;");
    lblGyroY  = new QLabel("Y: 0.0 dps", this); lblGyroY->setObjectName("ValueLabel"); lblGyroY->setStyleSheet("font-size: 18px; color: white;");
    lblGyroZ  = new QLabel("Z: 0.0 dps", this); lblGyroZ->setObjectName("ValueLabel"); lblGyroZ->setStyleSheet("font-size: 18px; color: white;");

    // Add to grid
    imuGrid->addWidget(lblAccelX, 1, 0); imuGrid->addWidget(lblGyroX, 1, 1);
    imuGrid->addWidget(lblAccelY, 2, 0); imuGrid->addWidget(lblGyroY, 2, 1);
    imuGrid->addWidget(lblAccelZ, 3, 0); imuGrid->addWidget(lblGyroZ, 3, 1);

    motionLayout->addLayout(imuGrid);
    
    
    // Add Horizon Widget Placeholder
    QLabel *lblHorizon = new QLabel("3D ATTITUDE VIEW", this);
    lblHorizon->setStyleSheet("color: #666; font-size: 12px; margin-top: 10px;");
    motionLayout->addWidget(lblHorizon);
    
    // Instantiate Custom 3D Cube Widget
    m_cube = new CubeWidget(this);
    motionLayout->addWidget(m_cube);

    contentLayout->addWidget(motionCard, 3); // Flex 3

    /* === Card 2: Environment Sensors === */
    QFrame *envCard = new QFrame(this);
    envCard->setObjectName("Card");
    QVBoxLayout *envLayout = new QVBoxLayout(envCard);
    envLayout->setContentsMargins(20, 20, 20, 20);

    QLabel *lblEnvTitle = new QLabel("ENVIRONMENT (AP3216C)", this);
    lblEnvTitle->setObjectName("CardTitle");
    envLayout->addWidget(lblEnvTitle);

    // Init Labels
    lblTemp   = new QLabel("25.0 °C", this);
    lblLight  = new QLabel("0 Lux", this);
    lblProx   = new QLabel("0", this);
    lblIR     = new QLabel("0", this);

    // Helper lambda for rows
    auto addEnvRow = [&](QString label, QLabel* valLabel, QString color) {
        QHBoxLayout *row = new QHBoxLayout();
        QLabel *name = new QLabel(label, this);
        name->setStyleSheet("color: #AAAAAA; font-size: 16px;");
        
        valLabel->setStyleSheet(QString("color: %1; font-size: 24px; font-weight: bold;").arg(color));
        valLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        
        row->addWidget(name);
        row->addStretch();
        row->addWidget(valLabel);
        
        envLayout->addLayout(row);
        
        // Separator
        QFrame *line = new QFrame();
        line->setFrameShape(QFrame::HLine);
        line->setStyleSheet("background-color: #333; max-height: 1px; border:none; margin-top:5px; margin-bottom:5px;");
        envLayout->addWidget(line);
    };

    addEnvRow("Temperature",   lblTemp,  "#FF9800"); // Orange
    addEnvRow("Ambient Light", lblLight, "#00BCD4"); // Cyan
    addEnvRow("Proximity",     lblProx,  "#E91E63"); // Pink
    addEnvRow("Infrared",      lblIR,    "#9C27B0"); // Purple

    envLayout->addStretch();
    contentLayout->addWidget(envCard, 2); // Flex 2

    /* 4. Start CAN Thread */
    m_thread = new CanThread(this);
    connect(m_thread, &CanThread::dataReceived, this, &Widget::updateDashboard);
    m_thread->start();
}

Widget::~Widget()
{
    // 退出时优雅关闭线程
    m_thread->stop();
    m_thread->wait();
}

void Widget::updateDashboard(VehicleData data)
{
    /* Physical Conversions */
    double ax_g = (double)data.accel_x / 16384.0;
    double ay_g = (double)data.accel_y / 16384.0;
    double az_g = (double)data.accel_z / 16384.0;

    double gx_d = (double)data.gyro_x / 131.0;
    double gy_d = (double)data.gyro_y / 131.0;
    double gz_d = (double)data.gyro_z / 131.0;

    double temp_c = (double)data.temp / 326.8 + 25.0;

    /* Update Motion UI */
    lblAccelX->setText(QString("X: %1 g").arg(ax_g, 0, 'f', 2));
    lblAccelY->setText(QString("Y: %1 g").arg(ay_g, 0, 'f', 2));
    lblAccelZ->setText(QString("Z: %1 g").arg(az_g, 0, 'f', 2));

    lblGyroX->setText(QString("X: %1 dps").arg(gx_d, 0, 'f', 1));
    lblGyroY->setText(QString("Y: %1 dps").arg(gy_d, 0, 'f', 1));
    lblGyroZ->setText(QString("Z: %1 dps").arg(gz_d, 0, 'f', 1));

    /* Update Environnment UI */
    lblTemp->setText(QString("%1 °C").arg(temp_c, 0, 'f', 1));
    lblLight->setText(QString("%1 Lux").arg(data.als));
    // PS and IR are raw values
    lblProx->setText(QString("%1").arg(data.ps));
    lblIR->setText(QString("%1").arg(data.ir));

    // Update Internal State for Visualization (3D Cube)
    if (m_cube) {
        m_cube->setAttitude(data.roll, data.pitch, data.yaw);
    }
    
    m_headlamp = data.headlamp_on;
    m_crash = data.crash_warning;
    
    // Trigger Repaint (for headlamp/crash on main widget)
    this->update();
}

void Widget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // 1. Crash Warning Overlay (Global)
    if (m_crash) {
        p.fillRect(rect(), QColor(255, 0, 0, 100)); // Red overlay
        p.setPen(Qt::white);
        p.setFont(QFont("Arial", 40, QFont::Bold));
        p.drawText(rect(), Qt::AlignCenter, "CRASH DETECTED!");
    }

    // 2. Headlamp Status (Update Icon Style instead of painting)
    if (m_headlamp) {
         lblHeadlampIcon->setStyleSheet("background-color: #FFEB3B; border-radius: 20px; border: 2px solid #FFF;");
    } else {
         lblHeadlampIcon->setStyleSheet("background-color: #333; border-radius: 20px; border: 2px solid #555;");
    }
    
    // Note: Horizon is now handled by m_horizon widget internally
}

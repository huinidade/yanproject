#include "can_thread.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <time.h>      // For clock_gettime
#include <QDebug>

CanThread::CanThread(QObject *parent) : QThread(parent), m_running(true), m_socket(-1)
{
    qRegisterMetaType<VehicleData>("VehicleData");
    // Initialize Kalman State
    kalmanRoll.init();
    kalmanPitch.init();
}

void CanThread::stop()
{
    m_running = false;
    if (m_socket >= 0) {
        close(m_socket);
        m_socket = -1;
    }
}

void CanThread::run()
{
    struct sockaddr_can addr;
    struct ifreq ifr;
    struct can_frame frame;
    int nbytes;
    
    // 初始化数据
    VehicleData vData;
    memset(&vData, 0, sizeof(vData));

    /* 1. 创建 socket */
    if ((m_socket = socket(PF_CAN, SOCK_RAW, CAN_RAW)) < 0) {
        qDebug() << "Error: Create Socket Failed";
        return;
    }

    strcpy(ifr.ifr_name, "can0");
    ioctl(m_socket, SIOCGIFINDEX, &ifr);

    memset(&addr, 0, sizeof(addr));
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;

    if (bind(m_socket, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        qDebug() << "Error: Bind Socket Failed";
        close(m_socket);
        return;
    }

    // AHRS State
    float angle_yaw = 0; // Integrated Yaw state
    struct timespec last_ts;
    clock_gettime(CLOCK_MONOTONIC, &last_ts);

    while(m_running) {
        fd_set rdfs;
        struct timeval tv;
        
        FD_ZERO(&rdfs);
        FD_SET(m_socket, &rdfs);
        
        // 超时 1s，方便检查 m_running
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        
        int ret = select(m_socket + 1, &rdfs, NULL, NULL, &tv);
        if (ret < 0) {
            break; // Error
        } else if (ret == 0) {
            continue; // Timeout
        }
        
        nbytes = read(m_socket, &frame, sizeof(struct can_frame));
        if (nbytes < 0) {
            break; 
        }

        /* 解析数据 */
        // 假设协议:
        // ID 0x201: Accel(6) + Temp(2)
        // ID 0x202: Gyro(6) 
        // ID 0x203: ALS(2) + PS(2) + Status(1)
        
        bool updated = false;

        if (frame.can_id == 0x201 && frame.can_dlc == 8) {
            unsigned short raw_ax = (frame.data[0] << 8) | frame.data[1];
            unsigned short raw_ay = (frame.data[2] << 8) | frame.data[3];
            unsigned short raw_az = (frame.data[4] << 8) | frame.data[5];

            // 2. Data Validity Check (Check for saturation/invalid values)
            if (raw_ax == 0x8000 || raw_ay == 0x8000 || raw_az == 0x8000) {
                 vData.sensor_fault = true;
                 // Don't update values if faulty
                 continue; 
            } else {
                 vData.sensor_fault = false;
            }

            vData.accel_x = raw_ax;
            vData.accel_y = raw_ay;
            vData.accel_z = raw_az;
            vData.temp    = (frame.data[6] << 8) | frame.data[7];
            updated = true;
        }
        else if (frame.can_id == 0x202 && frame.can_dlc == 6) {
            vData.gyro_x = (frame.data[0] << 8) | frame.data[1];
            vData.gyro_y = (frame.data[2] << 8) | frame.data[3];
            vData.gyro_z = (frame.data[4] << 8) | frame.data[5];
            
            /* --- 1. Dynamic dt Calculation --- */
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC, &now);
            float dt = (now.tv_sec - last_ts.tv_sec) + (now.tv_nsec - last_ts.tv_nsec) / 1e9f;
            last_ts = now;

            // Cap dt to prevent huge jumps if packet lost
            if (dt > 1.0f) dt = 0.01f; 
            if (dt < 0.0001f) dt = 0.01f;

            /* --- AHRS Update --- */
            float ax_g = vData.accel_x / 16384.0f;
            float ay_g = vData.accel_y / 16384.0f;
            float az_g = vData.accel_z / 16384.0f;
            // ICM20608 Default Range +/- 250 dps -> Sensitivity 131 LSB/dps
            float gx_ds = vData.gyro_x / 131.0f;
            float gy_ds = vData.gyro_y / 131.0f;
            float gz_ds = vData.gyro_z / 131.0f;

            // Calculate Accelerometer Angles
            // Pitch (Rotation around Y-axis)
            float acc_pitch = atan2(-ax_g, sqrt(ay_g*ay_g + az_g*az_g)) * 57.29578f;
            // Roll (Rotation around X-axis)
            float acc_roll = atan2(ay_g, az_g) * 57.29578f;

            /* --- 3. Simplified Kalman Filter Update (Replaces Comp Filter) --- */
            // Update Pitch using Gyro Y rate and Accel Pitch measurement
            vData.pitch = kalmanPitch.getAngle(acc_pitch, gy_ds, dt);
            
            // Update Roll using Gyro X rate and Accel Roll measurement
            vData.roll  = kalmanRoll.getAngle(acc_roll, gx_ds, dt);

            /* --- 4. Yaw Integration (Z-Axis) --- */
             // Deadzone to prevent drift when stationary
            if (fabs(gz_ds) > 0.5f) { 
                angle_yaw += gz_ds * dt; 
            }
            vData.yaw = angle_yaw;

            updated = true;
        }
        else if (frame.can_id == 0x203 && frame.can_dlc >= 5) {
            // New Format: ALS(2) + PS(2) + Status(1)
            vData.als = (frame.data[0] << 8) | frame.data[1];
            vData.ps  = (frame.data[2] << 8) | frame.data[3];
            // IR is not in new packet, keep old value or zero
            
            unsigned char flags = frame.data[4];
            vData.headlamp_on   = (flags & 0x01);
            vData.crash_warning = (flags & 0x02);
            
            updated = true;
        }

        if (updated) {
            emit dataReceived(vData);
        }
    }
}

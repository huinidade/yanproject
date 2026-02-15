#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <errno.h>

/*
 * sensor_gateway: 
 * 读取 /dev/icm20608 和 /dev/ap3216c 传感器数据，并通过 can0 接口发送出去。
 * 
 * CAN Protocol V2.0 Definition:
 * ID 0x201 (DLC 8): Accel X(2) + Accel Y(2) + Accel Z(2) + Temp(2)
 * ID 0x202 (DLC 6): Gyro X(2) + Gyro Y(2) + Gyro Z(2)
 * ID 0x203 (DLC 5): ALS(2) + PS(2) + Status(1)
 *      Status Bit 0: Headlamp (1=ON)
 *      Status Bit 1: Crash Warning (1=CRASH)
 */

int main(int argc, char *argv[])
{
    int fd_sensor, fd_light;
    int s_can;
    struct sockaddr_can addr;
    struct ifreq ifr;
    unsigned char sensor_buf[14];
    unsigned short light_buf[3]; /* IR, ALS, PS */
    struct can_frame frame;
    int ret;

    printf("Starting Sensor Gateway...\n");

    /* 1. 打开传感器驱动 */
    fd_sensor = open("/dev/icm20608", O_RDWR);
    if (fd_sensor < 0) {
        printf("Warning: Can't open /dev/icm20608.\n");
    }

    /* 1.1 打开光环境传感器 */
    fd_light = open("/dev/ap3216c", O_RDWR);
    if (fd_light < 0) {
        printf("Warning: Can't open /dev/ap3216c.\n");
    }
  
    /* 2. 初始化 CAN Socket */
    if ((s_can = socket(PF_CAN, SOCK_RAW, CAN_RAW)) < 0) {
        perror("Socket");
        return -1;
    }

    strcpy(ifr.ifr_name, "can0");
    ioctl(s_can, SIOCGIFINDEX, &ifr);

    memset(&addr, 0, sizeof(addr));
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;

    if (bind(s_can, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("Bind");
        return -1;
    }
    
    printf("Gateway running: Sensor -> CAN\n");

    /* 3. 循环转换数据 */
    unsigned char status_flags = 0;
    /* Thresholds */
    const unsigned short LIGHT_THRESHOLD_LOW = 10;
    const unsigned short LIGHT_THRESHOLD_HIGH = 20;
    const short CRASH_THRESHOLD = 3000; // Approx > 1.5g if 1g=2048 (default range 16g). If 2g range, 1g=16384. 
    // Assuming 2g range (16384/g) based on Dashboard calc. 1.5g = 24576. 
    // Let's use user's suggestion: 16384 * 1.5 = 24576.
    const short CRASH_VAL = 24576;

    while (1) {
        /* A. 读取 ICM20608 数据 */
        if (fd_sensor >= 0) {
            ret = read(fd_sensor, sensor_buf, sizeof(sensor_buf));
            
            if (ret == 14) {
                // Check Crash Detection (Accel Y is index 2,3)
                // Combining bytes to short (Big Endian as it comes from sensor registers typically, but read() usually gets raw. 
                // Let's assume sensor gives Big Endian or just check consistency.
                // In can_thread, parsing is (d[0]<<8)|d[1]. 
                // Let's treat sensor_buf as raw bytes.
                short az = (short)((sensor_buf[4] << 8) | sensor_buf[5]);
                
                if (abs(az) > CRASH_VAL) {
                    status_flags |= 0x02; // Crash
                    printf("!! CRASH DETECTED !! AZ: %d\n", az);
                } else {
                    status_flags &= ~0x02;
                }

                /* --- 发送帧 1: 加速度 + 温度 (0x201) --- */
                frame.can_id = 0x201;
                frame.can_dlc = 8;
                memcpy(frame.data, &sensor_buf[0], 8); 
                write(s_can, &frame, sizeof(frame));

                /* --- 发送帧 2: 陀螺仪 (0x202) --- */
                frame.can_id = 0x202;
                frame.can_dlc = 6;
                memcpy(frame.data, &sensor_buf[8], 6);
                write(s_can, &frame, sizeof(frame));
            }
        }

        /* B. 读取 AP3216C 数据 (IR, ALS, PS) */
        if (fd_light >= 0) {
            ret = read(fd_light, light_buf, sizeof(light_buf)); // Reads 6 bytes into short array
            /* 
             * NOTE: The ap3216c driver implementation returns 0 on success, 
             * violating standard read() behavior (which should return bytes read).
             * We must check for 0 here.
             */
            if (ret == 0) {
                unsigned short als = light_buf[1];
                unsigned short ps  = light_buf[2];

                // Check Auto Headlamp
                if (als < LIGHT_THRESHOLD_LOW) {
                    status_flags |= 0x01; // Lamp On
                } else if (als > LIGHT_THRESHOLD_HIGH) {
                    status_flags &= ~0x01; // Lamp Off
                }

                /* --- 发送帧 3: 环境光 + 状态 (0x203) --- */
                frame.can_id = 0x203;
                frame.can_dlc = 5; 
                
                // ALS (Big Endian)
                frame.data[0] = (als >> 8) & 0xFF;
                frame.data[1] = als & 0xFF;
                
                // PS
                frame.data[2] = (ps >> 8) & 0xFF;
                frame.data[3] = ps & 0xFF;
                
                // Status
                frame.data[4] = status_flags;

                write(s_can, &frame, sizeof(frame));
            }
        }

        /* 发送频率控制: 100ms (10Hz) */
        usleep(100000); 
    }

    if(fd_sensor >= 0) close(fd_sensor);
    if(fd_light >= 0) close(fd_light);
    close(s_can);
    return 0;
}

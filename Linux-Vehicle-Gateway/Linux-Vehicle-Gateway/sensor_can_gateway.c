#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>

/* 设备路径 */
#define DEV_ICM     "/dev/icm20608"
#define DEV_AP      "/dev/ap3216c"  
#define CAN_IFACE   "can0"

int main(int argc, char **argv)
{
    int fd_icm = -1;
    int fd_ap = -1;
    int s_can;
    int ret;
    
    struct sockaddr_can addr;
    struct ifreq ifr;
    struct can_frame frame;

    /* * 数据缓冲区 
     * ICM: 14字节 (AX, AY, AZ, T, GX, GY, GZ)
     * AP:  6字节 (IR, ALS, PS) - 假设驱动read返回的是3个unsigned short
     */
    unsigned char icm_buf[14]; 
    unsigned short ap_buf[3];

    /* ================= 1. 初始化 CAN ================= */
    s_can = socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (s_can < 0) { perror("Socket Error"); return -1; }

    strcpy(ifr.ifr_name, CAN_IFACE);
    ioctl(s_can, SIOCGIFINDEX, &ifr);

    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;

    if (bind(s_can, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("Bind Error");
        return -1;
    }

    /* ================= 2. 打开传感器 ================= */
    fd_icm = open(DEV_ICM, O_RDWR);
    if (fd_icm < 0) printf("Warning: ICM20608 not found! (Check driver)\n");

    fd_ap = open(DEV_AP, O_RDWR);
    if (fd_ap < 0) printf("Warning: AP3216C not found! (Check driver)\n");

    printf("Vehicle Gateway Started! [ICM + AP3216C -> CAN]\n");

    /* ================= 3. 主循环 ================= */
    while (1) {
        
        /* -------- 任务 A: 处理姿态传感器 (ICM20608) -------- */
        if (fd_icm > 0) {
            ret = read(fd_icm, icm_buf, sizeof(icm_buf));
            if (ret == 14) {
                /* 帧 1 (0x201): 加速度 + 温度 */
                frame.can_id = 0x201;
                frame.can_dlc = 8;
                memcpy(frame.data, &icm_buf[0], 8);
                write(s_can, &frame, sizeof(frame));

                /* 帧 2 (0x202): 陀螺仪 */
                frame.can_id = 0x202;
                frame.can_dlc = 6;
                memcpy(frame.data, &icm_buf[8], 6);
                write(s_can, &frame, sizeof(frame));
            }
        }

        /* -------- 任务 B: 处理光照传感器 (AP3216C) -------- */
        if (fd_ap > 0) {
            ret = read(fd_ap, ap_buf, sizeof(ap_buf));
            /* * 注意：AP3216C 驱动通常返回 6 个字节 (3个 unsigned short)
             * ap_buf[0]: IR (红外)
             * ap_buf[1]: ALS (光照)
             * ap_buf[2]: PS (距离)
             */
            if (ret == sizeof(ap_buf)) {
                /* 帧 3 (0x203): 环境光 + 距离 */
                frame.can_id = 0x203;
                frame.can_dlc = 4; // 只发 ALS 和 PS，共4字节
                
                // 填入 ALS (光照)
                frame.data[0] = ap_buf[1] & 0xFF;
                frame.data[1] = (ap_buf[1] >> 8) & 0xFF;
                
                // 填入 PS (距离)
                frame.data[2] = ap_buf[2] & 0xFF;
                frame.data[3] = (ap_buf[2] >> 8) & 0xFF;

                write(s_can, &frame, sizeof(frame));
                
                // 简单的调试打印
                // printf("ALS: %d, PS: %d\n", ap_buf[1], ap_buf[2]);
            }
        }

        /* 呼吸灯效果：10Hz 刷新率 */
        usleep(100000);
    }

    if (fd_icm > 0) close(fd_icm);
    if (fd_ap > 0) close(fd_ap);
    close(s_can);
    return 0;
}
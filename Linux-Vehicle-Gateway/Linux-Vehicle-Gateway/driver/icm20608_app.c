#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>

/*
 * usage: ./icm20608_app <filename>
 * example: ./icm20608_app /dev/icm20608
 */
int main(int argc, char *argv[])
{
    int fd;
    char *filename;
    signed short raw_data[7]; /* 存放原始数据: AX, AY, AZ, T, GX, GY, GZ */
    unsigned char databuf[14];
    int ret = 0;
    int i = 0;

    /* 加速度计、陀螺仪和温度的实际值变量 */
    float accel_x, accel_y, accel_z;
    float gyro_x, gyro_y, gyro_z;
    float temp;

    if (argc != 2) {
        printf("Error Usage!\r\n");
        return -1;
    }

    filename = argv[1];

    /* 1. 打开驱动文件 */
    fd = open(filename, O_RDWR);
    if (fd < 0) {
        printf("Can't open file %s\r\n", filename);
        return -1;
    }

    printf("ICM20608 App Start...\r\n");

    /* 2. 循环读取数据 */
    while (1) {
        /* 从驱动读取数据 */
        ret = read(fd, databuf, sizeof(databuf));
        if (ret == 0 || ret == 14) { /* 成功读取 */
            
            /* 
             * 数据解析:
             * databuf[0], [1] -> Accel X
             * databuf[2], [3] -> Accel Y
             * databuf[4], [5] -> Accel Z
             * databuf[6], [7] -> Temp
             * databuf[8], [9] -> Gyro X
             * databuf[10], [11] -> Gyro Y
             * databuf[12], [13] -> Gyro Z
             */

            for(i = 0; i < 7; i++) {
                /* 组合高低8位 (你是大端序还是小端序通常取决于传感器，ICM20608通常是大端输出，即高位在前) */
                /* 假设驱动直接透传了传感器数据，ICM20608寄存器是MSB first */
                raw_data[i] = ((signed short)databuf[i*2] << 8) | databuf[i*2+1];
            }

            /* 转换为实际物理量 (假设量程为默认值: Accel ±16g, Gyro ±2000dps) 
             * 具体系数需要根据配置的量程修改
             * ADC精度: 16bit
             *这里仅做简单打印，详细换算公式需参考Datasheet
             */
            
            printf("\r\nRaw Data:\r\n");
            printf("Accel: X=%d, Y=%d, Z=%d\r\n", raw_data[0], raw_data[1], raw_data[2]);
            printf("Temp:  %d\r\n", raw_data[3]);
            printf("Gyro:  X=%d, Y=%d, Z=%d\r\n", raw_data[4], raw_data[5], raw_data[6]);
            
            /* 
             * 粗略换算示例 (根据ICM20608 Datasheet):
             * Temp = (Raw / 326.8) + 25
             */
            temp = ((float)raw_data[3] - 25.0f) / 326.8f + 25.0f; // 公式可能略有不同，具体看手册
            printf("Temp(C): %.2f\r\n", temp);

        } else {
            printf("Read failed! ret = %d\r\n", ret);
        }
        
        /* 延时 500ms */
        usleep(500000); 
    }

    close(fd);
    return 0;
}

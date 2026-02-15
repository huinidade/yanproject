#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>

/*
 * usage: ./ap3216cApp <filename>
 * example: ./ap3216cApp /dev/ap3216c
 */
int main(int argc, char *argv[])
{
    int fd;
    char *filename;
    unsigned short databuf[3]; /* 存放 IR, ALS, PS */
    int ret = 0;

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

    printf("AP3216C App Start...\r\n");

    /* 2. 循环读取数据 */
    while (1) {
        /* 从驱动读取数据 */
        ret = read(fd, databuf, sizeof(databuf));
        if (ret == 0) {
            /* * databuf[0]: IR (红外)
             * databuf[1]: ALS (光照)
             * databuf[2]: PS (距离)
             */
            printf("IR=%d, ALS=%d, PS=%d\r\n", databuf[0], databuf[1], databuf[2]);
        }
        
        /* 延时 200ms，太快了刷屏看不清 */
        usleep(200000); 
    }

    /* 3. 关闭文件 */
    close(fd);
    return 0;
}
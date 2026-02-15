#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <linux/spi/spidev.h>
#include <unistd.h>
#include <string.h>
#include <time.h>
#include <math.h> 
#include <evl/thread.h>
#include <evl/clock.h>

typedef struct {
    uint32_t freq[4];      // M1, M2, M3, M4
    uint32_t sync_flag;    // 0x5A5A5A5A
} __attribute__((packed)) MotorCommand_t;

#define SYNC_VALID_FLAG  0x5A5A5A5AU

static uint8_t mode = SPI_MODE_0;
static uint8_t bits = 8;

/* ⚠️ 修改点 1: 降速到 50kHz，确保信号质量绝对稳定 */
static uint32_t speed = 8000000; 

int main() {
    int fd, evl_fd;
    const char *device = "/dev/spidev2.0";
    MotorCommand_t cmd = {0};
    struct timespec next_period;
    const int period_ns = 1000000; // 0.1ms
    uint32_t loop_count = 0;

    fd = open(device, O_RDWR);
    if (fd < 0) { perror("无法打开 SPI"); return -1; }
    
    ioctl(fd, SPI_IOC_WR_MODE, &mode);
    ioctl(fd, SPI_IOC_WR_BITS_PER_WORD, &bits);
    ioctl(fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed);

    evl_fd = evl_attach_self("evl-4axis-tester");
    if (evl_fd < 0) { perror("EVL attach 失败"); return -1; }

    printf(">>> EVL 4轴实时控制器已启动 (Speed: %d Hz) <<<\n", speed);
    printf("阶段 1: 同步加速\n");
    printf("阶段 2: 阶梯速度\n");
    printf("阶段 3: 正弦波\n");
    printf("阶段 4: 奇偶交替\n");

    cmd.sync_flag = SYNC_VALID_FLAG;
    evl_read_clock(CLOCK_MONOTONIC, &next_period);

    while(1) {
        next_period.tv_nsec += period_ns;
        if (next_period.tv_nsec >= 1000000000) {
            next_period.tv_sec++;
            next_period.tv_nsec -= 1000000000;
        }

        loop_count++;
        if (loop_count >= 20000) loop_count = 0; 

        if (loop_count < 5000) {
            uint32_t common_freq = (loop_count / 5000.0) * 400; 
            cmd.freq[0] = common_freq; cmd.freq[1] = common_freq;
            cmd.freq[2] = common_freq; cmd.freq[3] = common_freq;
        } 
        else if (loop_count < 10000) {
            cmd.freq[0] = 500; cmd.freq[1] = 300;
            cmd.freq[2] = 150; cmd.freq[3] = 50;
        } 
        else if (loop_count < 15000) {
            double t = (loop_count - 10000) * 0.001; 
            uint32_t wave = (uint32_t)(250 + 200 * sin(2 * 3.14 * t)); 
            cmd.freq[0] = wave; cmd.freq[1] = wave;
            cmd.freq[2] = wave; cmd.freq[3] = wave;
        } 
        else {
            int sub_phase = (loop_count / 500) % 2; 
            if (sub_phase == 0) {
                cmd.freq[0] = 300; cmd.freq[2] = 300;
                cmd.freq[1] = 0;   cmd.freq[3] = 0;
            } else {
                cmd.freq[0] = 0;   cmd.freq[2] = 0;
                cmd.freq[1] = 300; cmd.freq[3] = 300;
            }
        }

        int ret = write(fd, &cmd, sizeof(cmd));
        if (ret < 0) {
            perror("SPI Write Error");
            break;
        }

        /* ⚠️ 修改点 2: 每秒打印一次状态，让你知道它还活着 */
        if (loop_count % 1000 == 0) {
            printf("[Time %d.%03d] Sent: %d, %d, %d, %d\n", 
                   loop_count/1000, loop_count%1000, 
                   cmd.freq[0], cmd.freq[1], cmd.freq[2], cmd.freq[3]);
        }

        evl_sleep_until(CLOCK_MONOTONIC, &next_period);
    }

    // 停止
    memset(cmd.freq, 0, sizeof(cmd.freq));
    write(fd, &cmd, sizeof(cmd));
    close(fd);
    return 0;
}
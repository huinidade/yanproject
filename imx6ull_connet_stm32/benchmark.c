#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <linux/spi/spidev.h>
#include <unistd.h>
#include <string.h>
#include <time.h>
#include <evl/thread.h>
#include <evl/clock.h>

/* 定义测试样本数量：测试 10,000 次 (约 1秒) */
#define TEST_SAMPLES 10000

typedef struct {
    uint32_t freq[4];
    uint32_t sync_flag;
} __attribute__((packed)) MotorCommand_t;

static uint32_t speed = 8000000; // 8MHz (你的稳定高速)

/* 时间差计算辅助函数 (纳秒) */
static inline long diff_ns(struct timespec *start, struct timespec *end) {
    return (end->tv_sec - start->tv_sec) * 1000000000 + (end->tv_nsec - start->tv_nsec);
}

int main() {
    int fd, evl_fd;
    MotorCommand_t cmd = {0};
    struct timespec next_period, t_now, t_before_spi, t_after_spi;
    const int period_ns = 10000000; // 0.1ms (1kHz)
    
    /* 数据记录数组 (放在内存里，避免IO影响测试) */
    long *log_spi_time = malloc(TEST_SAMPLES * sizeof(long));
    long *log_jitter = malloc(TEST_SAMPLES * sizeof(long));

    /* 1. SPI Setup */
    fd = open("/dev/spidev2.0", O_RDWR);
    if (fd < 0) { perror("SPI Error"); return -1; }
    uint8_t mode = SPI_MODE_0; uint8_t bits = 8;
    ioctl(fd, SPI_IOC_WR_MODE, &mode);
    ioctl(fd, SPI_IOC_WR_BITS_PER_WORD, &bits);
    ioctl(fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed);

    /* 2. EVL Setup */
    evl_fd = evl_attach_self("evl-benchmark");
    if (evl_fd < 0) { perror("EVL Error"); return -1; }

    printf(">>> 开始性能压测 (Samples: %d, Freq: 10kHz, SPI: 8MHz) <<<\n", TEST_SAMPLES);
    printf("正在采集数据，请稍候...\n");

    /* 准备假数据 */
    cmd.sync_flag = 0x5A5A5A5A;
    cmd.freq[0] = 100; // 发送固定数据即可

    /* 对齐时间起点 */
    evl_read_clock(CLOCK_MONOTONIC, &next_period);

    for (int i = 0; i < TEST_SAMPLES; i++) {
        /* A. 计算下一次唤醒时间 */
        next_period.tv_nsec += period_ns;
        if (next_period.tv_nsec >= 1000000000) {
            next_period.tv_sec++;
            next_period.tv_nsec -= 1000000000;
        }

        /* B. 睡眠等待 (这是控制周期的基准) */
        evl_sleep_until(CLOCK_MONOTONIC, &next_period);

        /* C. 醒来瞬间：记录当前时间，计算抖动 */
        clock_gettime(CLOCK_MONOTONIC, &t_now);
        // Jitter = 实际唤醒时间 - 理论唤醒时间
        log_jitter[i] = diff_ns(&next_period, &t_now);

        /* D. 记录 SPI 开始时间 */
        clock_gettime(CLOCK_MONOTONIC, &t_before_spi);

        /* E. 执行 SPI 传输 (关键耗时点) */
        write(fd, &cmd, sizeof(cmd));

        /* F. 记录 SPI 结束时间 */
        clock_gettime(CLOCK_MONOTONIC, &t_after_spi);
        
        // SPI Time = 结束 - 开始
        log_spi_time[i] = diff_ns(&t_before_spi, &t_after_spi);
    }

    /* 3. 数据分析与报告 */
    long min_spi = 999999, max_spi = 0, sum_spi = 0;
    long min_jit = 999999, max_jit = -999999, sum_jit = 0;

    for (int i = 0; i < TEST_SAMPLES; i++) {
        // 统计 SPI
        if (log_spi_time[i] < min_spi) min_spi = log_spi_time[i];
        if (log_spi_time[i] > max_spi) max_spi = log_spi_time[i];
        sum_spi += log_spi_time[i];

        // 统计 Jitter
        if (log_jitter[i] < min_jit) min_jit = log_jitter[i];
        if (log_jitter[i] > max_jit) max_jit = log_jitter[i];
        sum_jit += log_jitter[i];
    }

    printf("\n========= 性能测试报告 =========\n");
    printf("[SPI 传输耗时] (理想值: ~25us)\n");
    printf("  Min: %ld us\n", min_spi / 1000);
    printf("  Max: %ld us\n", max_spi / 1000);
    printf("  Avg: %ld us\n", (sum_spi / TEST_SAMPLES) / 1000);
    
    printf("\n[RT 循环抖动] (理想值: <20us)\n");
    printf("  Min: %ld ns\n", min_jit);
    printf("  Max: %ld ns\n", max_jit);
    printf("  Avg: %ld ns\n", sum_jit / TEST_SAMPLES);
    printf("===============================\n");

    /* 4. 停止电机 */
    memset(&cmd, 0, sizeof(cmd));
    write(fd, &cmd, sizeof(cmd));
    
    close(fd);
    free(log_spi_time);
    free(log_jitter);
    return 0;
}
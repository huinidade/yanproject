#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <string.h>
#include <math.h>
#include <signal.h> // ⚡️ 引入信号处理库
#include <evl/thread.h>
#include <evl/clock.h>

/* ================== 地址映射 ================== */
#define ECSPI3_BASE     0x02010000 
#define IOMUXC_BASE     0x020E0000 
#define CCM_BASE        0x020C4000 
#define MAP_SIZE        4096
#define MAP_MASK        (MAP_SIZE - 1)

/* --- 寄存器 --- */
#define ECSPI_RXDATA    0x00
#define ECSPI_TXDATA    0x04
#define ECSPI_CONREG    0x08
#define ECSPI_CONFIGREG 0x0C
#define ECSPI_INTREG    0x10
#define ECSPI_STATREG   0x18
#define ECSPI_PERIODREG 0x1C
#define MUX_CTL_OFFSET  0x0094 
#define CCM_CCGR1       0x006C     

/* 3.75MHz 黄金频率配置 */
#define MY_CONREG_VAL    0x09F32011 
#define MY_CONFIGREG_VAL 0x00001100 
#define CONREG_XCH      (1 << 2)
#define STATREG_TC      (1 << 7)

typedef struct {
    uint32_t freq[4];
    uint32_t sync_flag;
} __attribute__((packed)) MotorCommand_t;

/* 全局变量，供信号处理函数使用 */
volatile uint32_t *spi_regs;
volatile uint32_t *iomux_regs;
volatile uint32_t *ccm_regs;
volatile int keep_running = 1; // ⚡️ 控制循环的开关

/* ⚡️ 信号处理函数：捕获 Ctrl+C */
void signal_handler(int sig) {
    if (sig == SIGINT) {
        printf("\n⚠️  捕获到 Ctrl+C！正在准备安全停机...\n");
        keep_running = 0; // 通知主循环退出
    }
}

void force_enable_clock() {
    volatile uint32_t *ccgr1 = (volatile uint32_t *)((char *)ccm_regs + CCM_CCGR1);
    *ccgr1 |= (3 << 4); 
    volatile uint32_t dummy = *ccgr1; (void)dummy;
}

void setup_hardware() {
    volatile uint32_t *mux_reg = (volatile uint32_t *)((char *)iomux_regs + MUX_CTL_OFFSET);
    *mux_reg = 0x2; 
    spi_regs[ECSPI_CONREG / 4] = 0; 
    spi_regs[ECSPI_CONREG / 4] = (1 << 0); 
    spi_regs[ECSPI_CONFIGREG / 4] = MY_CONFIGREG_VAL; 
    spi_regs[ECSPI_CONREG / 4] = MY_CONREG_VAL; 
    spi_regs[ECSPI_PERIODREG / 4] = 0;
    spi_regs[ECSPI_INTREG / 4] = 0; 
    printf(" -> 硬件就绪 (3.75MHz + 安全保护).\n");
}

/* ⚡️ 紧急制动函数 */
void emergency_stop() {
    printf("🛑 执行紧急制动序列...\n");
    
    MotorCommand_t stop_cmd = {0};
    stop_cmd.sync_flag = 0x5A5A5A5A; // 依然要发正确的 Sync Flag，否则 STM32 会以为是乱码而忽略

    // 1. 发送全 0 数据
    uint32_t *tx_words = (uint32_t *)&stop_cmd;
    for (int i = 0; i < 5; i++) {
        spi_regs[ECSPI_TXDATA / 4] = tx_words[i]; // 全是 0
    }

    // 2. 触发传输
    spi_regs[ECSPI_CONREG / 4] |= CONREG_XCH;

    // 3. 等待传输完成
    while (!(spi_regs[ECSPI_STATREG / 4] & STATREG_TC));
    
    // 4. 清除标志
    spi_regs[ECSPI_STATREG / 4] = STATREG_TC;
    char text[]= "echo 2010000.spi > /sys/bus/platform/drivers/spi_imx/bind\n";
    system(text);
    printf("✅ 电机已停转。安全退出。\n");
}

int main() {
    int mem_fd, evl_fd;
    struct timespec next_period;
    
    // ⚡️ 注册信号处理
    signal(SIGINT, signal_handler);
    char text[] = "echo 2010000.spi > /sys/bus/platform/drivers/spi_imx/unbind\n";
    system(text);
  

    if ((mem_fd = open("/dev/mem", O_RDWR | O_SYNC)) == -1) { perror("open /dev/mem"); return -1; }

    spi_regs = mmap(0, MAP_SIZE, PROT_READ|PROT_WRITE, MAP_SHARED, mem_fd, ECSPI3_BASE & ~MAP_MASK);
    spi_regs = (volatile uint32_t *)((char *)spi_regs + (ECSPI3_BASE & MAP_MASK));
    
    iomux_regs = mmap(0, MAP_SIZE, PROT_READ|PROT_WRITE, MAP_SHARED, mem_fd, IOMUXC_BASE & ~MAP_MASK);
    iomux_regs = (volatile uint32_t *)((char *)iomux_regs + (IOMUXC_BASE & MAP_MASK));
    
    ccm_regs = mmap(0, MAP_SIZE, PROT_READ|PROT_WRITE, MAP_SHARED, mem_fd, CCM_BASE & ~MAP_MASK);
    ccm_regs = (volatile uint32_t *)((char *)ccm_regs + (CCM_BASE & MAP_MASK));

    force_enable_clock();
    setup_hardware();

    evl_fd = evl_attach_self("safe-realtime-spi");
    if (evl_fd < 0) { perror("evl attach"); return -1; }

    printf(">>> 🛡️ 安全版 10kHz 控制器启动 (按 Ctrl+C 可安全停止) <<<\n");
    
    evl_read_clock(CLOCK_MONOTONIC, &next_period);
    MotorCommand_t cmd = {0};
    cmd.sync_flag = 0x5A5A5A5A; 
    
    uint32_t loop_count = 0;
    const int period_ns = 100000; 

    // ⚡️ 循环条件改为 keep_running
    while(keep_running) {
        next_period.tv_nsec += period_ns;
        if (next_period.tv_nsec >= 1000000000) {
            next_period.tv_sec++;
            next_period.tv_nsec -= 1000000000;
        }

        loop_count++;
        if (loop_count >= 20000) loop_count = 0;

        // 生成正弦波
        uint32_t target = 0;
        if (loop_count < 5000) target = (loop_count / 5000.0) * 400;
        else {
            double t = (loop_count - 5000) * 0.0001;
            target = (uint32_t)(250 + 200 * sin(2 * 3.14 * 1.0 * t));
        }

        cmd.freq[0] = __builtin_bswap32(target);
        cmd.freq[1] = __builtin_bswap32(target);
        cmd.freq[2] = __builtin_bswap32(target);
        cmd.freq[3] = __builtin_bswap32(target);

        uint32_t *tx_words = (uint32_t *)&cmd;
        for (int i = 0; i < 5; i++) {
            spi_regs[ECSPI_TXDATA / 4] = tx_words[i];
        }

        spi_regs[ECSPI_CONREG / 4] |= CONREG_XCH;
        while (!(spi_regs[ECSPI_STATREG / 4] & STATREG_TC));
        spi_regs[ECSPI_STATREG / 4] = STATREG_TC;
        
        for(int k=0; k<5; k++) {
            volatile uint32_t dump = spi_regs[ECSPI_RXDATA / 4]; (void)dump;
        }
        
        evl_sleep_until(CLOCK_MONOTONIC, &next_period);
    }

    // ⚡️ 循环结束，执行安全停机
    emergency_stop();
    
    return 0;
}
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <time.h>
#include <limits.h>
#include <errno.h>
#include <sched.h>
#include <evl/evl.h>
#include <evl/thread.h>
#include <evl/observable.h>
#include <evl/proxy.h> // 必须包含，用于IRQ处理

/* ================== 1. 硬件地址定义 ================== */
#define MAP_SIZE        4096
#define MAP_MASK        (MAP_SIZE - 1)

// SPI3
#define ECSPI3_BASE     0x02010000 
#define ECSPI_TXDATA    0x04
#define ECSPI_CONREG    0x08
#define ECSPI_CONFIGREG 0x0C
#define ECSPI_STATREG   0x18
#define ECSPI_RXDATA    0x00

// CCM (Clock)
#define CCM_BASE        0x020C4000 
#define CCM_CCGR0       0x0068      // EPIT2时钟控制位
#define CCM_CCGR1       0x006C      // SPI3时钟控制位

// IOMUX
#define IOMUXC_BASE     0x020E0000 
#define MUX_CTL_OFFSET  0x0094  

// ⚡️ EPIT2 (增强型周期中断定时器)
#define EPIT2_BASE      0x020D4000
#define EPIT_CR         0x00        // Control Register
#define EPIT_SR         0x04        // Status Register
#define EPIT_LR         0x08        // Load Register
#define EPIT_CMPR       0x0C        // Compare Register
#define EPIT_CNR        0x10        // Counter Register

// EPIT2 IRQ Number (i.MX6ULL GIC ID)
#define EPIT2_IRQ       89          

/* ================== 2. 宏定义与结构体 ================== */
#define HIST_OFFSET 100         
#define HIST_SIZE   200         

// SPI 配置值
#define MY_CONREG_VAL   0x09F32011 
#define MY_CONFIGREG_VAL 0x00001100 
#define CONREG_XCH      (1 << 2)
#define STATREG_TC      (1 << 7)
#define HW_TIMEOUT      100000 

// EPIT 控制位
#define EPIT_CR_EN      (1 << 0)
#define EPIT_CR_ENMOD   (1 << 1)
#define EPIT_CR_OCIEN   (1 << 2)
#define EPIT_CR_RLD     (1 << 3)
#define EPIT_CR_PRE_1   (0 << 4)    // 分频 = 1
#define EPIT_CR_CLKSRC  (1 << 24)   // Peripheral Clock (66MHz)

// 假设 IPG_CLK 为 66MHz (i.MX6ULL标准配置)
// 1ms = 66,000 counts
#define TIMER_LOAD_VAL  66000       

typedef struct { 
    uint32_t freq[4]; 
    uint32_t sync_flag; 
} __attribute__((packed)) MotorCommand_t;

typedef struct {
    int64_t count;
    uint64_t outlier_count;
    uint32_t histogram[HIST_SIZE + 1];
} JitterStats;

/* ================== 3. 全局变量 ================== */
void *base_spi = NULL, *base_iomux = NULL, *base_ccm = NULL, *base_epit = NULL;
volatile uint32_t *spi_regs = NULL;
volatile uint32_t *iomux_regs = NULL;
volatile uint32_t *ccm_regs = NULL;
volatile uint32_t *epit_regs = NULL;

volatile sig_atomic_t keep_running = 1;
MotorCommand_t cmd = {0};
JitterStats r_stats = {0};

/* ================== 4. 辅助函数 ================== */
static inline uint32_t host_to_spi(uint32_t value) { return __builtin_bswap32(value); }
void signal_handler(int sig) { if (sig == SIGINT) keep_running = 0; }

void force_enable_clocks() {
    // Enable SPI3 Clock
    volatile uint32_t *ccgr1 = (volatile uint32_t *)((char *)ccm_regs + CCM_CCGR1);
    *ccgr1 |= (3 << 4);
    
    // Enable EPIT2 Clock (CCGR0, bits 12-13)
    volatile uint32_t *ccgr0 = (volatile uint32_t *)((char *)ccm_regs + CCM_CCGR0);
    *ccgr0 |= (3 << 12);
    
    volatile uint32_t dummy = *ccgr1; (void)dummy;
}

void setup_hardware() {
    // 1. SPI MUX
    volatile uint32_t *mux_reg = (volatile uint32_t *)((char *)iomux_regs + MUX_CTL_OFFSET);
    *mux_reg = 0x2; 
    
    // 2. SPI Init
    spi_regs[ECSPI_CONREG / 4] = 0; 
    spi_regs[ECSPI_CONREG / 4] = (1 << 0); 
    spi_regs[ECSPI_CONFIGREG / 4] = MY_CONFIGREG_VAL; 
    spi_regs[ECSPI_CONREG / 4] = MY_CONREG_VAL; 
    
    // 3. EPIT2 Init (Stop first)
    epit_regs[EPIT_CR / 4] = 0; 
    // Software Reset
    epit_regs[EPIT_CR / 4] = (1 << 16); 
    while (epit_regs[EPIT_CR / 4] & (1 << 16)); // Wait reset
    
    // Configure EPIT2
    // Load Value: 66000 (1ms @ 66MHz)
    epit_regs[EPIT_LR / 4] = TIMER_LOAD_VAL;
    epit_regs[EPIT_CMPR / 4] = 0;
    
    // Clear Status
    epit_regs[EPIT_SR / 4] = 1; 
    
    printf(" -> [HW] 硬件就绪 (SPI+EPIT2)\n");
}

void start_timer() {
    // Enable, Reload mode, Interrupt Enable, Prescaler=1, ClkSrc=Peripheral
    epit_regs[EPIT_CR / 4] = EPIT_CR_EN | EPIT_CR_ENMOD | EPIT_CR_OCIEN | 
                             EPIT_CR_RLD | EPIT_CR_PRE_1 | EPIT_CR_CLKSRC;
    printf(" -> [TIMER] EPIT2 启动 (1ms 周期)\n");
}

void stop_timer() {
    if (epit_regs) epit_regs[EPIT_CR / 4] = 0;
}

void emergency_stop() {
    if (!spi_regs) return;
    MotorCommand_t stop_cmd = {0};
    stop_cmd.sync_flag = 0x5A5A5A5A;
    uint32_t *tx_buf = (uint32_t *)&stop_cmd;
    for (int i = 0; i < 5; i++) spi_regs[ECSPI_TXDATA / 4] = tx_buf[i];
    spi_regs[ECSPI_CONREG / 4] |= CONREG_XCH;
    int timeout = HW_TIMEOUT;
    while (!(spi_regs[ECSPI_STATREG / 4] & STATREG_TC) && --timeout);
    spi_regs[ECSPI_STATREG / 4] = STATREG_TC;
    system("echo 2010000.spi > /sys/bus/platform/drivers/spi_imx/bind");
    printf("\n✅ 安全停止\n");
}

void run_one_cycle(uint32_t loop_count) {
    uint32_t target = (loop_count < 500) ? 
        (uint32_t)((loop_count / 500.0) * 400) : 
        (uint32_t)(250 + 200 * sin(2 * M_PI * 1.0 * (loop_count - 500) * 0.001));

    cmd.freq[0] = host_to_spi(target);
    cmd.freq[1] = host_to_spi(target);
    cmd.freq[2] = host_to_spi(target);
    cmd.freq[3] = host_to_spi(target);

    uint32_t *tx_words = (uint32_t *)&cmd;
    for (int i = 0; i < 5; i++) spi_regs[ECSPI_TXDATA / 4] = tx_words[i];
    spi_regs[ECSPI_CONREG / 4] |= CONREG_XCH;
    
    int timeout = HW_TIMEOUT;
    while (!(spi_regs[ECSPI_STATREG / 4] & STATREG_TC) && --timeout);
    spi_regs[ECSPI_STATREG / 4] = STATREG_TC; 
    
    for(int k = 0; k < 5; k++) { volatile uint32_t d = spi_regs[ECSPI_RXDATA / 4]; (void)d; }
}

int main(int argc, char **argv) {
    int mem_fd = -1, irq_fd = -1;
    uint32_t loop_count = 0;

    if (geteuid() != 0) { fprintf(stderr, "❌ Root required\n"); return -1; }
    
    // CPU Binding
    cpu_set_t cpuset; CPU_ZERO(&cpuset); CPU_SET(0, &cpuset);
    sched_setaffinity(0, sizeof(cpuset), &cpuset);
    if (mlockall(MCL_CURRENT | MCL_FUTURE) == -1) { perror("❌ mlockall"); return -1; }
    
    signal(SIGINT, signal_handler);
    system("echo 2010000.spi > /sys/bus/platform/drivers/spi_imx/unbind 2>/dev/null");
    usleep(100000); 

    // Map Memory
    mem_fd = open("/dev/mem", O_RDWR | O_SYNC);
    base_ccm = mmap(0, MAP_SIZE, PROT_READ|PROT_WRITE, MAP_SHARED, mem_fd, CCM_BASE & ~MAP_MASK);
    ccm_regs = (volatile uint32_t *)((char *)base_ccm + (CCM_BASE & MAP_MASK));
    base_spi = mmap(0, MAP_SIZE, PROT_READ|PROT_WRITE, MAP_SHARED, mem_fd, ECSPI3_BASE & ~MAP_MASK);
    spi_regs = (volatile uint32_t *)((char *)base_spi + (ECSPI3_BASE & MAP_MASK));
    base_iomux = mmap(0, MAP_SIZE, PROT_READ|PROT_WRITE, MAP_SHARED, mem_fd, IOMUXC_BASE & ~MAP_MASK);
    iomux_regs = (volatile uint32_t *)((char *)base_iomux + (IOMUXC_BASE & MAP_MASK));
    base_epit = mmap(0, MAP_SIZE, PROT_READ|PROT_WRITE, MAP_SHARED, mem_fd, EPIT2_BASE & ~MAP_MASK);
    epit_regs = (volatile uint32_t *)((char *)base_epit + (EPIT2_BASE & MAP_MASK));

    force_enable_clocks();
    setup_hardware();

    // ⚡️⚡️ 1. 接管中断 (EPIT2 IRQ = 89) ⚡️⚡️
    // 注意：这需要 EVL 内核支持用户态中断
    irq_fd = evl_attach_irq(EPIT2_IRQ, "motor-irq");
    if (irq_fd < 0) { 
        perror("❌ evl_attach_irq failed (可能需要内核开启IRQ转发)"); 
        // 如果这里失败，通常是因为该IRQ没有被注册为OOB。
        // 对于i.MX6，可以尝试使用 GPIO 中断作为替代，但这里先试 EPIT2
        goto exit_cleanup;
    }
    
    // 启用中断
    if (evl_enable_irq(irq_fd) < 0) {
        perror("❌ evl_enable_irq failed");
        goto exit_cleanup;
    }

    printf(">>> V76: 终极硬实时 - EPIT2 中断驱动 <<<\n");

    // 启动定时器
    start_timer();
    
    uint64_t events;
    cmd.sync_flag = 0x5A5A5A5A; 
    
    // 主循环：不再 Sleep，而是等待中断
    while(keep_running) {
        // ⚡️ 2. 阻塞等待硬件中断 ⚡️
        // 这里的 read 会让出 CPU，直到 EPIT2 计数归零触发中断
        // 没有 sleep bug，没有时间计算，只有纯粹的硬件信号
        ssize_t ret = read(irq_fd, &events, sizeof(events));
        
        if (ret < 0) {
            perror("Wait IRQ failed");
            break;
        }

        // ⚡️ 3. 必须清除硬件中断标志 ⚡️
        // 否则中断会立即再次触发 (Interrupt Storm)
        epit_regs[EPIT_SR / 4] = 1; 

        // 4. 执行控制
        run_one_cycle(loop_count);
        
        r_stats.count++;
        loop_count++;
        
        if (loop_count % 1000 == 0) {
            printf("\r🚀 IRQ Running: %lu", r_stats.count);
            fflush(stdout);
        }
        if (loop_count >= 2000) loop_count = 0;
    }

exit_cleanup:
    stop_timer();
    printf("\n");
    emergency_stop();
    
    if (base_spi) munmap(base_spi, MAP_SIZE);
    if (base_iomux) munmap(base_iomux, MAP_SIZE);
    if (base_ccm) munmap(base_ccm, MAP_SIZE);
    if (base_epit) munmap(base_epit, MAP_SIZE);
    if (mem_fd > 0) close(mem_fd);
    if (irq_fd > 0) close(irq_fd);
    
    return 0;
}
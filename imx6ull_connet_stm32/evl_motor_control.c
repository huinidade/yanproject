/* 
 * -----------------------------------------------------------------------
 * 项目背景（答辩点）：
 * 在嵌入式 Linux 领域，普通的 SPI 驱动经过内核层层传递，延迟（Jitter）很大。
 * 为了实现 10kHz（每秒 1 万次）的电机控制，我们采用“暴力但高效”的方法：
 * 1. 绕过内核驱动：直接手动读写 i.MX6ULL 处理器的寄存器。
 * 2. 强实时系统：使用 EVL 内核确保关键代码不被 Linux 系统打断。
 * -----------------------------------------------------------------------
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <evl/thread.h>
#include <evl/clock.h>

/* 
 * 硬件基地址（查看数据手册得到）：
 * 想象 ARM 芯片是一个大蜂巢，每个寄存器就是一个特定的“小抽屉”。
 * 我们需要知道这些抽屉在整个蜂巢里的“门牌号”（物理地址）。
 */
#define ECSPI3_BASE     0x02010000  // SPI3 控制器的“总部”地址
#define IOMUXC_BASE     0x020E0000  // “交管局”地址：负责决定芯片引脚是干什么的（是串口还是SPI？）
#define CCM_BASE        0x020C4000  // “电力局”地址：负责给不同的硬件模块供电和送时钟信号

/* 内存映射参数：Linux 以 4KB 为一页（固定大小的搬运单位） */
#define MAP_SIZE        4096
#define MAP_MASK        (MAP_SIZE - 1)

/* 
 * SPI 寄存器内部偏移：
 * 总部里的不同“办公室”。总部是 0x02010000，加上偏移量就是具体功能的办公室。
 */
#define ECSPI_RXDATA    0x00     // [入件箱] 收到 STM32 发来的数据
#define ECSPI_TXDATA    0x04     // [出件箱] 要发给 STM32 的数据往这丢
#define ECSPI_CONREG    0x08     // [指挥部] 控制寄存器：开关、模式设置、传输启动
#define ECSPI_CONFIGREG 0x0C     // [配置单] 设置极性、相位（SPI 特有的通信“暗号”）
#define ECSPI_STATREG   0x18     // [状态牌] 告诉我们活儿干完了没
#define ECSPI_PERIODREG 0x1C     // [时钟节拍表] 调整传输速度

/* 具体的控制位：就像开关上的标签 */
#define CONREG_XCH      (1 << 2)  /* 启动按钮：置 1 后，硬件就开始疯狂摇晃引脚发报了 */
#define STATREG_TC      (1 << 7)  /* 干活完毕标志：Transfer Complete */

/* 
 * 魔数解析 (答辩利器)：
 * 为什么 CONREG 是 0x09F37011？
 * 0x09F = 159 -> 代表我们将一次性发送 160 位（20字节）的数据包。
 * 0x3   -> 我们的传输时钟分频。
 * 0x7   -> 将通道设置为“总指挥”（Master Mode）。
 * 0x1   -> 模块使能开关按钮。
 */
#define MY_CONREG_VAL    0x09F37011 
#define MY_CONFIGREG_VAL 0x00001100 

/* 
 * 通信“集装箱”：必须和 STM32 那边的结构体长得一模一样。
 * __attribute__((packed)) 的意思是：不要给由于对齐产生的空隙，紧凑排列！
 */
typedef struct {
    uint32_t freq[4];      /* 给 4 个轴的“速度指令”（以频率计） */
    uint32_t sync_flag;    /* “暗号”：0x5A5A5A5A。如果对不上，说明数据传乱了 */
} __attribute__((packed)) MotorCommand_t;

#define SYNC_FLAG_VAL 0x5A5A5A5A

/* 
 * 内存屏障（核心原理）：
 * ARM 处理器为了快，有时会偷偷改变指令顺序（乱序执行）。
 * dmb() 就是一道“防线”：确保这行之前的内存操作彻底写进硬件，再执行下一行。
 */
#define dmb() __asm__ __volatile__ ("dmb" : : : "memory")

/* CPU 稍作休息：不要死命抢总线，让出一点点指令周期给其他处理单元 */
#define cpu_relax() __asm__ __volatile__("yield" ::: "memory")

/* 全局变量：加 volatile 告诉编译器“不要自作聪明缓存我，每次都从内存/寄存器里硬读” */
volatile uint32_t *spi_regs;
volatile uint32_t *iomux_regs;
volatile uint32_t *ccm_regs;
volatile int keep_running = 1;

/* 
 * 预计算正弦波表：
 * 在程序启动前就把数据预先存好。
 * 为什么？因为 10kHz 的循环里，每一微秒都弥足珍贵。
 * 调用 sinf() 需要复杂的浮点运算，查表（Table Lookup）只需要读取内存，快得多！
 */
#define SINE_TABLE_SIZE 10000 
uint32_t sine_table[SINE_TABLE_SIZE];

void pre_calculate_sine_table() {
    printf("正在预计算正弦波表...\n");
    for(int i=0; i<SINE_TABLE_SIZE; i++) {
        float t = (float)i / SINE_TABLE_SIZE; 
        // 模拟一个 300Hz 到 800Hz 变动频率的正弦曲线
        sine_table[i] = (uint32_t)(550 + 250 * sinf(2 * 3.14159f * t));
    }
}

/* 捕获 Ctrl+C，让程序能优雅地停下来，而不是瞬间暴毙 */
void signal_handler(int sig) {
    if (sig == SIGINT) {
        keep_running = 0;
    }
}


/* 
 * 物理地址映射：把硬件地址变成程序能直接点到的指针。
 * 这是一个“跨越次元壁”的操作：将芯片底层的物理寄存器映射到 Linux 进程的虚拟空间。
 */
static void* map_phys(off_t target_base) {
    // 1. 打开“大门”：/dev/mem 代表整个芯片的物理内存世界
    int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd == -1) {
        perror("错误：打不开 /dev/mem，请检查 root 权限！");
        exit(1);
    }
    // 2. 建立映射：把目标物理地址开始的一块空间映射到本程序
    void *map = mmap(0, MAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, target_base & ~MAP_MASK);
    close(fd);
    if (map == (void *)-1) {
        perror("mmap 映射失败");
        exit(1);
    }
    // 3. 返回偏移后的准确指针
    return (void *)((char *)map + (target_base & MAP_MASK));
}

/* 
 * 强制开启模块时钟：
 * i.MX6ULL 的电源管理很激进。如果内核驱动卸载了，它可能认为没人在用 SPI，就断了电。
 * 断电后读写寄存器会导致“总线错误”（Bus Error）。
 * 我们直接在 CCM (时钟模块) 里把 SPI3 的时钟锁死在“开启”状态。
 */
void force_enable_clock() {
    volatile uint32_t *ccgr1 = (volatile uint32_t *)((char *)ccm_regs + CCM_CCGR1);
    // 写入二进制 11：确保即便 CPU 休息，SPI 模块也有电
    *ccgr1 |= (3 << 4); 
    volatile uint32_t dummy = *ccgr1; (void)dummy;
}

/* 硬件配置：设置引脚和 SPI 内部逻辑 */
void setup_hardware() {
    /* 1. 配置引脚复用 (IOMUX)：指定 UART2_TX 脚现在变身成 SPI3_SS0 (片选信号) */
    volatile uint32_t *mux_reg = (volatile uint32_t *)((char *)iomux_regs + MUX_CTL_OFFSET);
    *mux_reg = 0x2; // 设置为模式 ALT2 (对应数据手册)

    /* 2. 初始化寄存器：按照数据手册的流程走一遍 */
    spi_regs[ECSPI_CONREG / 4] = 0; // 先清空/重置开关
    spi_regs[ECSPI_CONREG / 4] = (1 << 0); // 开启模块使能 (EN=1)
    
    spi_regs[ECSPI_CONFIGREG / 4] = MY_CONFIGREG_VAL; // 填入极性/相位配置
    spi_regs[ECSPI_CONREG / 4] = MY_CONREG_VAL;       // 填入长度/主从模式/分频
    
    spi_regs[ECSPI_PERIODREG / 4] = 0;
    spi_regs[ECSPI_INTREG / 4] = 0; // 关闭中断：我们用的是高效的轮询法
    
    printf("硬件配置完毕：时钟已锁、引脚已由交管局切换、寄存器参数已填妥。\n");
}

int main() {
    int evl_fd;
    struct timespec next_period;
    uint32_t loop_count = 0;
    
    signal(SIGINT, signal_handler);

    /* 
     * 1. 卸载内核驱动 (金蝉脱壳)：
     * Linux 内核就像一个占着厨位的老师傅（驱动程序）。
     * 我们要亲自下厨，就得先写信（unbind）请他离开，把 SPI 的灶台（寄存器控制权）让给我们。
     */
    system("echo 2010000.spi > /sys/bus/platform/drivers/spi_imx/unbind 2>/dev/null");
    
    // 2. 物理地址映射：建立直接通向硬件的“传送门”
    spi_regs = map_phys(ECSPI3_BASE);
    iomux_regs = map_phys(IOMUXC_BASE);
    ccm_regs = map_phys(CCM_BASE);

    // 3. 硬件准备
    force_enable_clock();
    setup_hardware();
    pre_calculate_sine_table();

    /* 
     * 4. 关键：加入 EVL 实时核心：
     * 这是把我们的程序变成“特等公民”的过程。
     * 从这一刻起，我们就受专门的实时内核保护，即便 Linux 炸了，我们也能准时执行逻辑。
     */
    evl_fd = evl_attach_self("evl-motor-controller");
    if (evl_fd < 0) {
        perror("加入 EVL 核心失败！");
        return -1;
    }

    /* 
     * 5. 锁定内存 (mlockall)：
     * 告诉操作系统：“我的这部分代码和数据死也要死在内存里”。
     * 坚决不允许系统为了省空间把我挪到硬盘（Swap），硬盘太慢会引发灾难性的控制延迟。
     */
    if (mlockall(MCL_CURRENT | MCL_FUTURE)) {
        perror("锁定内存失败");
        return -1;
    }
    
    /* 6. 设置顶级优先级：98 线（越接近 99 越高） */
    struct sched_param param = { .sched_priority = 98 };
    if (sched_setscheduler(0, SCHED_FIFO, &param)) {
        perror("实时调度策略设置失败（可能需要 sudo）");
    }

    printf("实时驱动已起航！预计循环周期：0.1 毫秒 (10,000Hz)... (Ctrl+C 停车)\n");

    MotorCommand_t cmd;
    cmd.sync_flag = SYNC_FLAG_VAL; 

    /* 性能统计：证明我们的定时有多准 */
    long long min_lat = 1000000000LL, max_lat = -1000000000LL;
    long long sum_lat = 0;
    int lat_count = 0;

    // 获取当前基准时间
    if (evl_read_clock(EVL_CLOCK_MONOTONIC, &next_period) < 0) {
        perror("获取时钟失败");
        return -1;
    }

    /* ========================================================== */
    /* 核心实时控制循环 (10kHz = 每 100,000 纳秒执行一次) */
    /* ========================================================== */
    while (keep_running) {
        // 设定下一个唤醒时刻点：当前循环开始时间 + 100,000 纳秒（0.1毫秒）
        next_period.tv_nsec += 100000;
        if (next_period.tv_nsec >= 1000000000) {
            next_period.tv_sec++;
            next_period.tv_nsec -= 1000000000;
        }
        
        /* 
         * 滞后检查：
         * 如果发现由于某种原因我们落后于目标时间超过 1ms 了，
         * 不要试图疯狂赶进度，那样会积压指令。
         * 我们直接把基准时间重置到“现在”，重新开始。
         */
        struct timespec check_now;
        evl_read_clock(EVL_CLOCK_MONOTONIC, &check_now);
        long long current_lag = (check_now.tv_sec - next_period.tv_sec) * 1000000000LL + 
                                (check_now.tv_nsec - next_period.tv_nsec);
        
        if (current_lag > 1000000) { 
             if (lat_count == 0) printf("系统有过载警告 (%lld ns)，正在重置时间轴。\n", current_lag);
             next_period = check_now;
        }

        // 核心动作：精准休眠。系统会在我们要的那一纳秒精准唤醒！
        if (evl_sleep_until(EVL_CLOCK_MONOTONIC, &next_period) < 0) {
            perror("休眠失败");
            break;
        }

        /* --- 实时抖动测试 (性能体检) --- */
        struct timespec now;
        evl_read_clock(EVL_CLOCK_MONOTONIC, &now);
        // 延迟 = 实际醒来时间 - 理论目标时间 (Jitter)
        long long latency = (now.tv_sec - next_period.tv_sec) * 1000000000LL + 
                            (now.tv_nsec - next_period.tv_nsec);
        
        if (latency < min_lat) min_lat = latency;
        if (latency > max_lat) max_lat = latency;
        sum_lat += latency;
        lat_count++;

        if (lat_count >= 10000) { // 每隔一秒总结一次
            /* 
             * 注意：在实时循环里调用 printf 是很奢侈的。
             * 它会导致“模式切换”(Mode Switch)，即线程由实时内核管辖暂时交给 Linux 管辖。
             * 但为了调试方便，我们每秒钟才打印一次。
             */
            printf("[性能面板] 抖动: Min=%lldns, Max=%lldns, Avg=%lldns\n", 
                   min_lat, max_lat, sum_lat / lat_count);
            min_lat = 1000000000LL; max_lat = -1000000000LL;
            sum_lat = 0; lat_count = 0;
        }
        /* ---------------------------- */

        loop_count++;
        // 1. 获取指令频率：查表获取刚才预先算好的“正弦频率”
        uint32_t freq = sine_table[loop_count % SINE_TABLE_SIZE];

        // 2. 准备数据包：转换端序（大端序）
        // 想象 STM32 是一台只接“高位在前”纸条的电报机，我们要按它的习惯重新排布字节。
        cmd.freq[0] = __builtin_bswap32(freq); // X轴
        cmd.freq[1] = __builtin_bswap32(freq); // Y轴
        cmd.freq[2] = __builtin_bswap32(freq); // Z轴
        cmd.freq[3] = __builtin_bswap32(freq); // A轴
        
        // 3. 填入发送缓冲区 (TX FIFO)：将 20 字节丢进芯片的“出件箱”寄存器
        uint32_t tx_buf[5];
        memcpy(tx_buf, &cmd, sizeof(tx_buf));
        for(int i=0; i<5; i++) {
            spi_regs[ECSPI_TXDATA / 4] = tx_buf[i];
        }

        dmb(); // 屏障：确保数据全部真的躺进寄存器了，再通知硬件发货

        // 4. 动手开始：按下“立即交换”按钮 (XCH 位)
        spi_regs[ECSPI_CONREG / 4] |= CONREG_XCH;

        // 5. 等待发完 (轮询)：既然我们是系统里的顶级线程，就一直盯着状态标志看
        int timeout = 5000;
        register uint32_t stat_addr_offset = ECSPI_STATREG / 4;
        while (!(spi_regs[stat_addr_offset] & STATREG_TC)) {
            if (--timeout == 0) {
                 printf("警告：SPI 通信超时！硬件可能无响应。\n");
                 break; 
            }
            cpu_relax(); // 稍作喘息
        }
        
        // 6. 清除完成标志：硬件设计约定，写 1 代表清除这个“干完活”的标记位
        spi_regs[ECSPI_STATREG / 4] = STATREG_TC;
        dmb();
        
        // 7. 处理“垃圾接收”：
        // SPI 是全双工的。哪怕我们不想要对方的数据，也得把它的接收箱读空。
        // 不读走的话，RX FIFO 会溢满，导致下一次传输的数据由于爆仓而产生偏移。
        for(int i=0; i<5; i++) {
             volatile uint32_t dummy = spi_regs[ECSPI_RXDATA / 4];
             (void)dummy;
        }
    }

    /* 退出后的善后工作：停稳机器 */
    printf("\n正在紧急停下电机...\n");
    memset(cmd.freq, 0, sizeof(cmd.freq));
    
    uint32_t stop_buf[5];
    memcpy(stop_buf, &cmd, sizeof(stop_buf));
    for(int i=0; i<5; i++) spi_regs[ECSPI_TXDATA / 4] = stop_buf[i];
    
    spi_regs[ECSPI_CONREG / 4] |= CONREG_XCH;
    while (!(spi_regs[ECSPI_STATREG / 4] & STATREG_TC));
    spi_regs[ECSPI_STATREG / 4] = STATREG_TC;

    printf("重新绑定内核驱动，任务圆满结束。\n");
    // 重新让 Linux 原生驱动接管硬件
    system("echo 2010000.spi > /sys/bus/platform/drivers/spi_imx/bind 2>/dev/null");

    return 0;
}

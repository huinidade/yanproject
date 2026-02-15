#ifndef _AP3216C_H
#define _AP3216C_H

/* * 1. 系统类寄存器
 */
#define AP3216C_SYSTEMCONG 0x00 /* 配置寄存器：控制复位、模式选择 */
#define AP3216C_INTSTATUS                                                      \
  0x01 /* 中断状态：ALS and PS interrupt status output */
#define AP3216C_INTCLEAR 0x02 /* Auto/semi clear INT pin selector */

/* * 2. 数据类寄存器 (10位或16位数据被拆分成高低字节)
 */
/* 红外数据 (IR) - 10 bit */
#define AP3216C_IRDATALOW 0x0A
#define AP3216C_IRDATAHIHG 0x0B

/* 环境光数据 (ALS) - 16 bit */

#define AP3216C_ALSDATALOW 0x0C
#define AP3216C_ALSDATAHIGH 0x0D

/* 接近/距离数据 (PS) - 10 bit */

#define AP3216C_PSDATALOW 0x0E
#define AP3216C_PSDATAHIGH 0x0F

/* * 3. 配置类寄存器 (用于初始化)*/

#define AP3216C_ALSCONF 0x10      /* ALS 增益、积分时间 */
#define AP3216C_PSCONF 0x20       /* PS 增益、积分时间 */
#define AP3216C_PSLED 0x21        /* LED 驱动电流*/
#define AP3216C_PS_MEAS_RATE 0x23 /* PS Mean Time (时间基准) */
#define AP3216C_PS_WAIT_TIME 0x24 /* PS Waiting Time (等待时间) */

#endif

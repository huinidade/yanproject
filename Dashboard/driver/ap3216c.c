#include "ap3216c.h"
#include <asm-generic/errno-base.h>
#include <linux/cdev.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/gpio.h>
#include <linux/i2c.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/types.h>

#define AP3216C_CNT 1
#define AP3216C_NAME "ap3216c"
/* 
 * AP3216C 设备结构体
 */
struct  ap3216c_dev
{
  /* data */
  dev_t devid;                /* 设备号 (主设备号 + 次设备号) */
  struct cdev cdev;           /* 字符设备结构体，内核使用它来表示一个字符设备 */
  struct class *class;        /* 设备类，用于在 /sys/class 下创建类目录 */
  struct device *device;      /* 设备，用于在 /dev 下创建设备节点 */
  int major;                  /* 主设备号 */
  
  /* 
   * 私有数据指针
   * 在 AP3216C 驱动中，这里通常指向 i2c_client 结构体。
   * i2c_client 在 probe 函数中被传递进来，保存到这里，
   * 以便在 read/write 函数中使用 I2C 客户端实例进行通信。
   */
  void *private_data;         
  
  unsigned short ir, als, ps; /* 传感器数据: IR(红外), ALS(环境光), PS(接近) */
};
static struct ap3216c_dev ap3216cdev;

/* 
 * I2C 客户端指针
 * 在非设备树模式下，我们需要手动创建 I2C 客户端。
 * 这个全局变量用于保存 i2c_new_client_device 返回的指针，
 * 以便在模块卸载时注销设备。
 */
static struct i2c_client *ap3216c_client;
/* ---------------- I2C 底层读写函数 ---------------- */

/*
 * @description : 从 AP3216C 读取多个寄存器数据
 * @param - dev : AP3216C 设备结构体指针
 * @param - reg : 要读取的寄存器首地址
 * @param - val : 读取到的数据缓冲区
 * @param - len : 要读取的数据长度
 * @return      : 0 成功; 负值 失败
 */
static int ap3216c_read_regs(struct ap3216c_dev *dev, u8 reg, void *val, int len)
{
    int ret;
    /* 
     * i2c_msg 结构体数组，用于描述 I2C 传输的消息。
     * 读取操作通常需要两个消息：
     * 1. 发送要读取的寄存器地址 (写操作)
     * 2. 读取设备返回的数据 (读操作)
     */
    struct i2c_msg msg[2];
    
    /* 获取 I2C 客户端指针，它包含了 I2C 从机地址和适配器信息 */
    struct i2c_client *client = (struct i2c_client *)dev->private_data;

    /* 
     * Msg 0: 发送寄存器地址 
     */
    msg[0].addr = client->addr; // I2C 从机地址
    msg[0].flags = 0;           // 标志位为 0 表示这是一个写操作 (Write)
    msg[0].buf = &reg;          // 数据缓冲区指向要发送的寄存器地址
    msg[0].len = 1;             // 发送数据的长度为 1 字节 (寄存器地址)

    /* 
     * Msg 1: 读取数据 
     */
    msg[1].addr = client->addr; // I2C 从机地址
    msg[1].flags = I2C_M_RD;    // 标志位 I2C_M_RD 表示这是一个读操作 (Read)
    msg[1].buf = val;           // 数据缓冲区指向接收数据的 buffer
    msg[1].len = len;           // 读取数据的长度

    /* 
     * i2c_transfer 是 I2C 核心层提供的传输函数
     * adapter: I2C 适配器
     * msg: 消息数组
     * num: 消息数量 (这里是 2)
     * 返回值: 成功发送/接收的消息数量
     */
    ret = i2c_transfer(client->adapter, msg, 2);
    
    /* 判断是否传输了 2 个消息 */
    if(ret == 2) {
        ret = 0; // 成功
    } else {
        printk("i2c read failed=%d reg=%06x\n", ret, reg);
        ret = -EREMOTEIO; // I/O 错误
    }
    return ret;
}

/*
 * @description : 向 AP3216C 写一个寄存器
 * @param - dev : AP3216C 设备结构体指针
 * @param - reg : 要写入的寄存器地址
 * @param - data: 要写入的数据
 * @return      : 无
 */
static void ap3216c_write_reg(struct ap3216c_dev *dev, u8 reg, u8 data)
{
    u8 buf[2];
    struct i2c_msg msg;
    struct i2c_client *client = (struct i2c_client *)dev->private_data;

    /* 构建要发送的数据包: [寄存器地址] [数据] */
    buf[0] = reg;
    buf[1] = data;

    /*
     * 写操作只需要一个消息
     */
    msg.addr = client->addr;    // I2C 从机地址
    msg.flags = 0;              // 标志位为 0 表示这是一个写操作
    msg.buf = buf;              // 数据缓冲区包含寄存器地址和数据
    msg.len = 2;                // 数据长度为 2 字节

    /* 执行 I2C 传输 */
    i2c_transfer(client->adapter, &msg, 1);
}

/*
 * @description : 读取传感器数据 (核心处理逻辑)
 *                依次读取 IR, ALS, PS 数据寄存器，并组合成 16位 数值。
 * @param - dev : 设备结构体
 * @return      : 无
 */
void ap3216c_readdata(struct ap3216c_dev *dev)
{
    unsigned char buf[6]; // 用于存储读取到的 6 个字节数据
    unsigned char i = 0;

    /* 
     * 循环读取 6 个字节数据
     * 寄存器地址连续: 
     * IR_DATA_LOW (0xA), IR_DATA_HIGH (0xB)
     * ALS_DATA_LOW (0xC), ALS_DATA_HIGH (0xD)
     * PS_DATA_LOW (0xE), PS_DATA_HIGH (0xF)
     */
    for(i = 0; i < 6; i++) {
        ap3216c_read_regs(dev, AP3216C_IRDATALOW + i, &buf[i], 1);
    }

    /* 
     * 解析 IR (红外线) 数据 
     * buf[0]: IR_DATA_LOW
     * buf[1]: IR_DATA_HIGH
     * Bit 7 of Low Byte 是数据无效位 (Invalid)，如果为 1，表示数据不可靠
     */
    if(buf[0] & 0x80)
        dev->ir = 0; // 数据无效
    else
        /* 
         * 组合高低字节
         * IR 数据格式参考数据手册: High Byte 左移，加上 Low Byte 的低位
         */
        dev->ir = ((unsigned short)buf[1] << 2) | (buf[0] & 0x03);

    /* 
     * 解析 ALS (环境光) 数据 
     * buf[2]: ALS_DATA_LOW
     * buf[3]: ALS_DATA_HIGH
     * 直接组合成 16 位整数
     */
    dev->als = ((unsigned short)buf[3] << 8) | buf[2];

    /* 
     * 解析 PS (接近距离) 数据 
     * buf[4]: PS_DATA_LOW
     * buf[5]: PS_DATA_HIGH
     * Bit 6 of Low Byte 是数据无效位
     */
    if(buf[4] & 0x40)
        dev->ps = 0; // 数据无效
    else
        /* 
         * 组合高低字节
         * PS 数据格式参考数据手册: High Byte 的低 6 位左移 4 位，加上 Low Byte 的低 4 位
         */
        dev->ps = ((unsigned short)(buf[5] & 0x3F) << 4) | (buf[4] & 0x0F);
}

/* ---------------- 字符设备操作接口 ---------------- */

/*
 * @description : 打开设备
 *                当用户应用程序调用 open 函数打开设备节点时，此函数被调用。
 *                这里主要负责初始化 AP3216C 传感器。
 * @param - inode : inode 节点
 * @param - filp  : 设备文件指针
 * @return        : 0 成功; 其他 失败
 */
static int ap3216c_open(struct inode *inode, struct file *filp)
{
    /* 
     * 设置私有数据
     * 将 ap3216cdev 结构体指针赋值给 filp->private_data
     * 这样在 read/write/ioctl 等函数中可以直接获取设备结构体
     */
    filp->private_data = &ap3216cdev;

    /* 
     * 初始化 AP3216C 传感器
     * 通过 I2C 总线向传感器写入配置指令
     */

    /* 1. 软复位 (SW Reset) 
     * 写入 0x04 到 System Configuration 寄存器
     */
    ap3216c_write_reg(&ap3216cdev, AP3216C_SYSTEMCONG, 0x04);
    mdelay(50); /* 等待复位完成 (手册要求 > 10ms) */

    /* 
     * 2. 开启所有功能 (ALS + PS + IR) 
     * 写入 0x03 到 System Configuration 寄存器
     * 根据手册: 0x03 = 0000 0011 -> ALS and PS+IR function active
     */
    ap3216c_write_reg(&ap3216cdev, AP3216C_SYSTEMCONG, 0x03);
    
    printk("AP3216C: Sensor Initialized (Reset -> Enable)\n");
    return 0;
}

/*
 * @description : 从设备读取数据
 * @param - filp : 文件描述符
 * @param - buf  : 返回给用户的数据缓冲区
 * @param - cnt  : 要读取的数据长度
 * @param - off  : 偏移量
 * @return       : 读取的字节数，如果失败返回负值
 */
static ssize_t ap3216c_read(struct file *filp, char __user *buf, size_t cnt, loff_t *off)
{
    unsigned short data[3]; // IR, ALS, PS 3个 16位数据，共 6 字节
    long err = 0;
    
    /* 获取设备结构体指针 */
    struct ap3216c_dev *dev = (struct ap3216c_dev *)filp->private_data;

    /* 
     * 读取硬件数据 
     * 调用 ap3216c_readdata 通过 I2C 读取传感器寄存器
     */
    ap3216c_readdata(dev);

    /* 整理数据到暂存数组 */
    data[0] = dev->ir;  /* IR 数据 */
    data[1] = dev->als; /* ALS 数据 */
    data[2] = dev->ps;  /* PS 数据 */

    /* 
     * 将数据拷贝到用户空间 
     * copy_to_user(to, from, n)
     */
    err = copy_to_user(buf, data, sizeof(data));
    return 0;
}
/*
 * 字符设备操作函数集合
 */
static struct file_operations ap3216c_ops = 
{
  /* data */
  .owner = THIS_MODULE,
  .read = ap3216c_read,  // 对应用户层的 read 函数
  .open = ap3216c_open,  // 对应用户层的 open 函数
};

/*
 * @description : I2C 驱动 probe 函数
 *                当 I2C 设备和驱动匹配成功后，内核会调用此函数
 * @param - client: I2C 客户端，包含了 I2C 设备的地址、适配器等信息
 * @param - id    : I2C 设备 ID
 * @return        : 0 成功; 其他 失败
 */
static int ap3216c_probe(struct i2c_client *client, const struct i2c_device_id *id)
{
  /* 
   * 当驱动与设备匹配成功时，打印 probe 信息
   */
  printk("ap3216c driver probe...\n");
  if (ap3216cdev.major)
  {
    /* 如果定义了主设备号，则使用静态分配 */
    ap3216cdev.devid = MKDEV(ap3216cdev.major,0);
    register_chrdev_region(ap3216cdev.devid,AP3216C_CNT,AP3216C_NAME);

  }else{
    /* 如果没有定义主设备号，则动态分配 */
    alloc_chrdev_region(&ap3216cdev.devid,0,AP3216C_CNT,AP3216C_NAME);
    ap3216cdev.major = MAJOR(ap3216cdev.devid); // 获取分配到的主设备号
  }
  
  /* 注册字符设备 */
  cdev_init(&ap3216cdev.cdev, &ap3216c_ops);  // 初始化 cdev 结构体，关联 file_operations
  cdev_add(&ap3216cdev.cdev,ap3216cdev.devid,AP3216C_CNT); // 添加字符设备到内核
  
  /* 
   * 自动创建设备节点 
   */
  /* 创建类 */
  ap3216cdev.class = class_create(THIS_MODULE,AP3216C_NAME);
  if (IS_ERR(ap3216cdev.class)) {
    /* 创建类失败 */
    return PTR_ERR(ap3216cdev.class);
  } 
  /* 创建设备 */
  ap3216cdev.device = device_create(ap3216cdev.class,NULL,ap3216cdev.devid,NULL,AP3216C_NAME);
  
  /* 
   * 保存 i2c_client 指针
   * 将 probe 函数传入的 client 指针保存到设备结构体的 private_data 成员中
   * 这样在 read/write 函数中就可以通过设备结构体访问到 i2c_client，进而进行 I2C 通信
   */
  ap3216cdev.private_data = client;
  printk("ap3216c driver init success...\n");
  
  return 0;
}


/*
 * @description : I2C 驱动 remove 函数
 *                当 I2C 驱动被卸载或设备被移除时调用
 * @param - client: I2C 客户端
 * @return        : 0 成功
 */
static void ap3216c_remove(struct i2c_client *client)
{
  /* 
   * 注销字符设备驱动
   */
  /* 删除设备 */
  device_destroy(ap3216cdev.class,ap3216cdev.devid);
  /* 删除类 */
  class_destroy(ap3216cdev.class);
  /* 删除字符设备 */
  cdev_del(&ap3216cdev.cdev);
  /* 释放设备号 */
  unregister_chrdev_region(ap3216cdev.devid,AP3216C_CNT);
  printk("ap3216c driver remove...\n");
  // return 0;
}
/*
 * I2C 设备 ID 列表
 * 用于匹配非设备树方式下的设备和驱动
 */
static const struct i2c_device_id ap3216c_id[] = {
  {"alientek,ap3216c", 0},
  {}
};

/*
 * I2C 驱动结构体
 */
struct i2c_driver ap3216c_driver =
{
  /* data */
  .probe = ap3216c_probe,    // Probe 函数: 当驱动和设备匹配时调用
  .remove = ap3216c_remove,  // Remove 函数: 当驱动/设备卸载时调用
  .driver = {
    .name = "alientek,ap3216c", // 驱动名称
    .owner = THIS_MODULE,
  },
  .id_table = ap3216c_id,    // 传统的 ID 匹配表
};

/*
 * @description : 驱动入口函数
 * @param       : 无
 * @return      : 0 成功
 */
static int __init ap3216c_init(void)
{
  int ret = 0;
  struct i2c_adapter *i2c_adap;    // I2C 适配器指针
  struct i2c_board_info i2c_info;  // I2C 板级信息结构体

  /* 1. 注册 I2C 驱动 */
  ret = i2c_add_driver(&ap3216c_driver);
  if (ret != 0) {
    printk("AP3216C: Can't add i2c driver\n");
    return ret;
  }

  /* 
   * 2. 获取 I2C 适配器 (I2C0) 
   * 这里假设使用 I2C0，参数 0 表示 adapter 的编号。
   * 如果使用设备树，内核会自动处理，这里演示的是手动注册 I2C 设备的方法。
   */
  i2c_adap = i2c_get_adapter(0);
  if (!i2c_adap) {
    printk("AP3216C: Error! Can't get I2C adapter 0\n");
    i2c_del_driver(&ap3216c_driver);
    return -ENODEV;
  }

  /* 
   * 3. 创建 I2C 客户端设备 (i2c_client)
   * 填充 i2c_board_info 结构体，描述 I2C 设备的信息 
   */
  memset(&i2c_info, 0, sizeof(struct i2c_board_info));
  strlcpy(i2c_info.type, "alientek,ap3216c", I2C_NAME_SIZE); // 设备名称，必须与驱动中的 id_table 匹配
  i2c_info.addr = 0x1E; /* AP3216C 的 I2C 地址 */

  /*
   * 创建新的 I2C 客户端
   * i2c_new_client_device 会创建 i2c_client 结构体，并将其注册到 I2C 总线上。
   * 这会触发 I2C 核心去匹配驱动，最终调用 ap3216c_probe。
   */
  ap3216c_client = i2c_new_client_device(i2c_adap, &i2c_info);
  
  /*
   * 释放适配器引用计数
   * i2c_get_adapter 会增加引用计数，使用完后需要释放
   */
  i2c_put_adapter(i2c_adap);

  if (IS_ERR(ap3216c_client)) {
    printk("AP3216C: Error! Can't create i2c client\n");
    i2c_del_driver(&ap3216c_driver);
    return PTR_ERR(ap3216c_client);
  }
  
  printk("AP3216C: Module Loaded & Device Registered Manually!\n");
  return 0;
}

/*
 * @description : 驱动出口函数
 * @param       : 无
 * @return      : 无
 */
static void __exit ap3216c_exit(void)
{
  /* 注销 I2C 客户端设备 */
  i2c_unregister_device(ap3216c_client);
  /* 注销 I2C 驱动 */
  i2c_del_driver(&ap3216c_driver);
  printk("ap3216c driver exit...\n");
}
module_init(ap3216c_init);
module_exit(ap3216c_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Alientek");
MODULE_DESCRIPTION("AP3216C Driver");
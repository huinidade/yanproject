#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/errno.h>
#include <linux/gpio.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/spi/spi.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/of.h>
#include <linux/of_device.h>

/* 寄存器定义 */
#define ICM20_REG_WHO_AM_I      0x75
#define ICM20_REG_PWR_MGMT_1    0x6B
#define ICM20_REG_PWR_MGMT_2    0x6C
#define ICM20_REG_ACCEL_XOUT_H  0x3B
#define ICM20_REG_GYRO_XOUT_H   0x43
#define ICM20_ID_G              0xAF  // ICM20608G ID
#define ICM20_ID_D              0xAE  // ICM20608D ID

/* 设备结构体 */
struct icm20608_dev {
    dev_t devid;            // 设备号
    struct cdev cdev;       // cdev结构体
    struct class *class;    // 类
    struct device *device;  // 设备
    struct spi_device *spi; // 保存spi指针
    int major;              // 主设备号
    int minor;              // 次设备号
};

struct icm20608_dev icm20608; // 全局实例

/* SPI 读寄存器 */
static u8 icm20608_read_reg(struct spi_device *spi, u8 reg)
{
    u8 tx_buf[1];
    u8 rx_buf[1];
    int ret;

    /* 最高位(Bit7)置1表示读取 */
    tx_buf[0] = reg | 0x80;

    /* spi_write_then_read 会自动处理 DMA 对齐问题 */
    ret = spi_write_then_read(spi, tx_buf, 1, rx_buf, 1);
    if (ret < 0) {
        printk("ICM20608: Read reg 0x%02X failed\n", reg);
        return 0;
    }
    return rx_buf[0];
}

/* SPI 连续读寄存器 */
static int icm20608_read_regs(struct icm20608_dev *dev, u8 reg, void *buf, int len)
{
    u8 tx_data = reg | 0x80;
    return spi_write_then_read(dev->spi, &tx_data, 1, buf, len);
}

/* SPI 写寄存器 */
static void icm20608_write_reg(struct spi_device *spi, u8 reg, u8 value)
{
    u8 tx_buf[2];
    int ret;

    /* 最高位(Bit7)置0表示写 */
    tx_buf[0] = reg & 0x7F; 
    tx_buf[1] = value;
    
    ret = spi_write(spi, tx_buf, 2);
    if (ret < 0) {
        printk("ICM20608: Write reg 0x%02X failed\n", reg);
    }
}

/* 寄存器初始化逻辑 */
static void icm20608_reg_init(struct spi_device *spi)
{
    u8 value;
    printk("ICM20608: Starting Init on SPI Device: %s\n", dev_name(&spi->dev));

    /* 1. 复位 */
    icm20608_write_reg(spi, ICM20_REG_PWR_MGMT_1, 0x80);
    mdelay(50);
    icm20608_write_reg(spi, ICM20_REG_PWR_MGMT_1, 0x01); // 解除睡眠
    mdelay(50);

    /* 2. 读取 ID */
    value = icm20608_read_reg(spi, ICM20_REG_WHO_AM_I);
    printk("ICM20608: Read ID = 0x%02X\n", value);

    if (value == ICM20_ID_G || value == ICM20_ID_D) {
        printk("ICM20608: >>> Device Match Success! <<<\n");
    } else {
        printk("ICM20608: >>> Device ID Mismatch! <<< (Check connection)\n");
    }
}

/* 字符设备操作函数 */
static int icm20608_open(struct inode *inode, struct file *filp)
{
    filp->private_data = &icm20608; /* 设置私有数据 */
    return 0;
}

static ssize_t icm20608_read(struct file *filp, char __user *buf, size_t cnt, loff_t *off)
{
    int ret = 0;
    unsigned char data[14];
    struct icm20608_dev *dev = (struct icm20608_dev *)filp->private_data;

    /* 读取加速度计(6)+温度(2)+陀螺仪(6) = 14字节 */
    ret = icm20608_read_regs(dev, ICM20_REG_ACCEL_XOUT_H, data, 14);
    if (ret < 0) {
        return ret;
    }

    /* 将数据发送给用户空间 */
    ret = copy_to_user(buf, data, sizeof(data));
    if (ret) {
        return -EFAULT;
    }
    return sizeof(data);
}

static int icm20608_release(struct inode *inode, struct file *filp)
{
    return 0;
}

static const struct file_operations icm20608_fops = {
    .owner = THIS_MODULE,
    .open = icm20608_open,
    .read = icm20608_read,
    .release = icm20608_release,
};

/* Probe 函数 - 当SPI设备和驱动匹配成功时执行 */
static int icm20608_probe(struct spi_device *spi)
{
    int ret = 0;

    printk("ICM20608: Probe Called (Match DT Success)\n");

    /* 1. 初始化 SPI 接口 */
    spi->mode = SPI_MODE_0;
    spi_setup(spi); // 速率通常由设备树指定，这里只设 mode

    /* 2. 初始化传感器寄存器 */
    icm20608_reg_init(spi);
    icm20608.spi = spi;

    /* 3. 注册字符设备驱动 */
    // 3.1 创建设备号
    if (icm20608.major) {
        icm20608.devid = MKDEV(icm20608.major, 0);
        ret = register_chrdev_region(icm20608.devid, 1, "icm20608");
    } else {
        ret = alloc_chrdev_region(&icm20608.devid, 0, 1, "icm20608");
        icm20608.major = MAJOR(icm20608.devid);
        icm20608.minor = MINOR(icm20608.devid);
    }
    if (ret < 0) {
        printk("ICM20608: Failed to allocate devid\n");
        return ret;
    }
    printk("ICM20608: Major = %d, Minor = %d\n", icm20608.major, icm20608.minor);

    // 3.2 初始化 CDEV
    icm20608.cdev.owner = THIS_MODULE;
    cdev_init(&icm20608.cdev, &icm20608_fops);
    ret = cdev_add(&icm20608.cdev, icm20608.devid, 1);
    if (ret < 0) {
        printk("ICM20608: Failed to add cdev\n");
        goto fail_cdev;
    }

    // 3.3 创建类 (自动创建 /dev/icm20608)
    icm20608.class = class_create(THIS_MODULE, "icm20608");
    if (IS_ERR(icm20608.class)) {
        printk("ICM20608: Failed to create class\n");
        ret = PTR_ERR(icm20608.class);
        goto fail_class;
    }

    // 3.4 创建设备
    icm20608.device = device_create(icm20608.class, NULL, icm20608.devid, NULL, "icm20608");
    if (IS_ERR(icm20608.device)) {
        printk("ICM20608: Failed to create device\n");
        ret = PTR_ERR(icm20608.device);
        goto fail_device;
    }

    return 0;

/* 错误处理 (倒序销毁) */
fail_device:
    class_destroy(icm20608.class);
fail_class:
    cdev_del(&icm20608.cdev);
fail_cdev:
    unregister_chrdev_region(icm20608.devid, 1);
    return ret;
}

static int icm20608_remove(struct spi_device *spi)
{
    /* 倒序销毁资源 */
    cdev_del(&icm20608.cdev);
    unregister_chrdev_region(icm20608.devid, 1);

    device_destroy(icm20608.class, icm20608.devid);
    class_destroy(icm20608.class);
    
    printk("ICM20608: Driver Removed\n");
    return 0;
}

/* 设备树匹配列表 */
static const struct of_device_id icm20608_of_match[] = {
    { .compatible = "alientek,icm20608" },
    { /* Sentinel */ }
};
MODULE_DEVICE_TABLE(of, icm20608_of_match);

/* 传统匹配列表 (可选，为了兼容性) */
static const struct spi_device_id icm20608_id[] = {
    { "icm20608", 0 },
    { }
};
MODULE_DEVICE_TABLE(spi, icm20608_id);

static struct spi_driver icm20608_driver = {
    .probe = icm20608_probe,
    .remove = icm20608_remove,
    .driver = {
        .name = "icm20608",
        .owner = THIS_MODULE,
        .of_match_table = icm20608_of_match, /* 关键：关联设备树 */
    },
    .id_table = icm20608_id,
};

/* 只需要注册 SPI 驱动，不需要再手动注册 Device */
static int __init icm20608_init(void)
{
    return spi_register_driver(&icm20608_driver);
}

static void __exit icm20608_exit(void)
{
    spi_unregister_driver(&icm20608_driver);
}

module_init(icm20608_init);
module_exit(icm20608_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("ATK_User");

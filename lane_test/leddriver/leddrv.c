#include <linux/types.h> 
#include <linux/kernel.h> 
#include <linux/delay.h> 
#include <linux/init.h> 
#include <linux/module.h> 
#include <linux/errno.h> 
#include <linux/gpio.h> 
#include <linux/cdev.h> 
#include <linux/device.h> 
#include <linux/of_gpio.h> 
#include <linux/semaphore.h> 
#include <linux/timer.h> 
#include <linux/irq.h> 
#include <linux/wait.h>
#include <linux/poll.h> 
#include <linux/fs.h> 
#include <linux/fcntl.h> 
#include <linux/platform_device.h> 
#include <asm/uaccess.h> 
#include <asm/io.h> 

  #define LEDDEV_CNT 1
  #define LEDDEV_NAME "camera_led"
  #define LEDON 1
  #define LEDOFF 0

  //register names

static void __iomem *IMX6UL_CCM_CCGR1;
static void __iomem *SW_MUX_GPIO1_IO03;
static void __iomem *SW_PAD_GPIO1_IO03;
static void __iomem *GPIO1_DR;
static void __iomem *GPIO1_GDIR;

struct leddrv_dev
{
    dev_t devid;
    struct cdev cdev;
    struct class *leddrv_class;
    struct device *leddrv_device;
    int major;
};

struct leddrv_dev leddrv;

void led0_switch(u8 status){
    u32 val = 0;
    if (status==LEDON){
        val = readl(GPIO1_DR);
        val  = val &~(1<<3);
        writel(val,GPIO1_DR);
    }else if (status == LEDOFF )
    {
        val = readl(GPIO1_DR);
        val = val|(1<<3);
        writel(val,GPIO1_DR);
    }   
}
static int leddrv_open(struct inode *inode,struct file *filp){
    filp->private_data = &leddrv;
    return 0;
}
static ssize_t led_write(struct file *filp,const char __user *buf,size_t cnt,loff_t *offt){
    int retvalue;
    unsigned char databuf[1];
    unsigned char ledstat;

    if(cnt == 0) return 0;

    /* Only copy 1 byte to avoid buffer overflow if cnt > 1 (e.g. "echo 0" sends "0\n") */
    retvalue = copy_from_user(databuf, buf, 1);
    if (retvalue){
        printk("kernel write failed!\n");
        return -EFAULT;
    }
    ledstat = databuf[0];

    /* Handle ASCII '0' and '1' from shell echo commands */
    if (ledstat == '1') ledstat = LEDON;
    else if (ledstat == '0') ledstat = LEDOFF;

    switch (ledstat){
        case LEDON:
            led0_switch(LEDON);
            break;
        case LEDOFF:
            led0_switch(LEDOFF);
            break;
        default:
            break;
    }
    return cnt;
}

static struct file_operations led_fops = {
    .owner = THIS_MODULE,
    .open = leddrv_open,
    .write = led_write,
};
static int led_probe(struct platform_device *dev){
    //1.寄存器地址映射
    int i = 0;
    int ressize[5];
    u32 val = 0;
    struct resource *ledrsource[5];
    printk("led device init...\n");
    for (i=0;i<5;i++){
        ledrsource[i]  = platform_get_resource(dev,IORESOURCE_MEM,i);
        if (!ledrsource[i]){
            printk("led get resource %d failed\n",i);
            return -ENODEV;
        }
        ressize[i] = resource_size(ledrsource[i]);
    }
    IMX6UL_CCM_CCGR1 = ioremap(ledrsource[0]->start,ressize[0]);
    SW_MUX_GPIO1_IO03 = ioremap(ledrsource[1]->start,ressize[1]);
    SW_PAD_GPIO1_IO03 = ioremap(ledrsource[2]->start,ressize[2]);
    GPIO1_DR = ioremap(ledrsource[3]->start,ressize[3]);
    GPIO1_GDIR = ioremap(ledrsource[4]->start,ressize[4]);

    val = readl(IMX6UL_CCM_CCGR1);
    val = val&~(3<<26);
    val = val|(3<<26);
    writel(val,IMX6UL_CCM_CCGR1);

    writel(5,SW_MUX_GPIO1_IO03);
    writel(0x10B0,SW_PAD_GPIO1_IO03);

    val = readl(GPIO1_GDIR);
    val = val&~(1<<3);
    val = val|(1<<3);
    writel(val,GPIO1_GDIR);

    val = readl(GPIO1_DR);
    val = val|(1<<3);
    writel(val,GPIO1_DR);

    //2.注册字符设备驱动
    if (leddrv.major){
        leddrv.devid = MKDEV(leddrv.major,0);
        register_chrdev_region(leddrv.devid,LEDDEV_CNT,LEDDEV_NAME);
    }else{
        alloc_chrdev_region(&leddrv.devid,0,LEDDEV_CNT,LEDDEV_NAME);
        leddrv.major = MAJOR(leddrv.devid);
    }
    leddrv.cdev.owner = THIS_MODULE;
    cdev_init(&leddrv.cdev,&led_fops);
    cdev_add(&leddrv.cdev,leddrv.devid,LEDDEV_CNT);
    leddrv.leddrv_class = class_create(THIS_MODULE,LEDDEV_NAME);
    if (IS_ERR(leddrv.leddrv_class)){
        return PTR_ERR(leddrv.leddrv_class);
    }
    leddrv.leddrv_device = device_create(leddrv.leddrv_class,NULL,leddrv.devid,NULL,LEDDEV_NAME);
    if (IS_ERR(leddrv.leddrv_device)){
        return PTR_ERR(leddrv.leddrv_device);
    }
    return 0;

}

static int led_remove(struct platform_device *pdev){
    u32 val = 0;
    //1.关闭LED
    val = readl(GPIO1_DR);
    val = val|(1<<3);
    writel(val,GPIO1_DR);
    //2.取消映射
    iounmap(IMX6UL_CCM_CCGR1);
    iounmap(SW_MUX_GPIO1_IO03);
    iounmap(SW_PAD_GPIO1_IO03);
    iounmap(GPIO1_DR);
    iounmap(GPIO1_GDIR);
    //3.注销字符设备驱动
    cdev_del(&leddrv.cdev);
    unregister_chrdev_region(leddrv.devid,LEDDEV_CNT);
    device_destroy(leddrv.leddrv_class,leddrv.devid);
    class_destroy(leddrv.leddrv_class);
    printk("led device removed\n");
    return 0;
}

static struct platform_driver leddrv_platform_driver = {
    .probe = led_probe,
    .remove = led_remove,
    .driver = {
        .name = LEDDEV_NAME,
        .owner = THIS_MODULE,
        .of_match_table = NULL,
    },//这是struct device_driver 机构提供的成员
};
static int __init leddrv_init(void){
    return platform_driver_register(&leddrv_platform_driver);
}
static void __exit leddrv_exit(void){
    platform_driver_unregister(&leddrv_platform_driver);
}   

module_init(leddrv_init)
module_exit(leddrv_exit)
MODULE_LICENSE("GPL");
MODULE_AUTHOR("YAN");

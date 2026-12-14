#include <linux/init.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/errno.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#include <linux/ioport.h>
#include <asm/io.h>
#include <linux/interrupt.h>
#include <linux/gpio.h>
#include <linux/poll.h>

#include "my_ioctl.h"

#define MAX_BUF 26

static unsigned int device_major = 120;
static unsigned int device_minor_start = 0;
static unsigned int device_minor_count = 4;
static dev_t devt;
static struct cdev *my_cdev;

static char rbuf[MAX_BUF];
static char wbuf[MAX_BUF];

#define RP1_PERI_BASE		0x1f00000000UL
const static uint8_t LED_GPIO_PINS[] = {
	3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
};
#define PINS (sizeof(LED_GPIO_PINS) / sizeof(LED_GPIO_PINS[0]))

/* IO_BANK0 */
#define IO_PHY_BASE		(RP1_PERI_BASE + 0xd0000)
#define IO_PHY_SIZE		0x100
#define IO_GPIOn_CTRL(n)	(0x004 + (n) * 8)

/* SYS_RIO0 */
#define RIO_PHY_BASE		(RP1_PERI_BASE + 0xe0000)
#define RIO_PHY_SIZE		0x4000
#define RIO_SET_OUT		0x2000
#define RIO_SET_OE		0x2004
#define RIO_CLR_OUT		0x3000
#define RIO_CLR_OE		0x3004

/* PADS_BANK0 */
#define PADS_PHY_BASE		(RP1_PERI_BASE + 0xf0000)
#define PADS_PHY_SIZE		0x100
#define PADS_GPIOn(n)		(0x04 + (n) * 4)

#define CONF_REQUEST_MEM_REGION_EN 0

static volatile unsigned long io_base;
static volatile unsigned long rio_base;
static volatile unsigned long pads_base;
#if CONF_REQUEST_MEM_REGION_EN
static struct resource *io_mem;
static struct resource *rio_mem;
static struct resource *pads_mem;
#endif

#define GPIO_BASE 569



#include <linux/platform_device.h>
#define DEVICE_NAME "my_pdev"

struct my_platform_config {
	int led_status;
};

#define CONF_DT 0

#if CONF_DT
#include <linux/version.h>
#include <linux/mod_devicetable.h>
#include <linux/property.h>
#endif

static resource_size_t io_phy_base;
static resource_size_t io_phy_size;
static resource_size_t rio_phy_base;
static resource_size_t rio_phy_size;
static resource_size_t pads_phy_base;
static resource_size_t pads_phy_size;



static int led_status = 0;

static void led_init(void)
{
	int i;
	for(i = 0; i < PINS; i++){
		iowrite32((0x1 << LED_GPIO_PINS[i]), (void *)(rio_base + RIO_CLR_OUT));
		iowrite32((0x1 << LED_GPIO_PINS[i]), (void *)(rio_base + RIO_SET_OE));
		iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(LED_GPIO_PINS[i]))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(LED_GPIO_PINS[i])));
		iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(LED_GPIO_PINS[i]))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(LED_GPIO_PINS[i])));
	}
}

static bool is_led_gpio(int gpio_pin)
{
	size_t i;
	for (i = 0; i < PINS; i++) {
		if ((int)LED_GPIO_PINS[i] == gpio_pin)
			return true;
	}
	return false;
}

static void led_on(int gpio_pin)
{
	if (!rio_base || !is_led_gpio(gpio_pin))
		return;
	iowrite32((1U << gpio_pin), (void __iomem *)(rio_base + RIO_SET_OUT));
}

static void led_off(int gpio_pin)
{
	if (!rio_base || !is_led_gpio(gpio_pin))
		return;
	iowrite32((1U << gpio_pin), (void __iomem *)(rio_base + RIO_CLR_OUT));
}

static void led_clear(void)
{
	size_t i;
	if (!rio_base)
		return;
	for (i = 0; i < PINS; i++) {
		iowrite32((1U << LED_GPIO_PINS[i]), (void __iomem *)(rio_base + RIO_CLR_OUT));
	}
}

static long device_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int ret = 0, data = 0;

	switch(cmd) {
		case MY_IOCTL_CMD_ONE:
			break;
		case MY_IOCTL_CMD_TWO:
			if(copy_from_user(&data, (int *)arg, sizeof(int))) {
				return -EFAULT;
			}
			ret = 2;
			break;
		/* 커널 devtest device_ioctl() 쪽 */
		case MY_IOCTL_CMD_LED_ON_GPIO:
    		if (copy_from_user(&data, (int __user *)arg, sizeof(data))) {
        		return -EFAULT;
    		}
    		led_on(data);
    		break;

		case MY_IOCTL_CMD_LED_CLEAR:
    		led_clear();
    		break;

		case MY_IOCTL_CMD_LED_OFF_GPIO:
			if(copy_from_user(&data, (int *)arg, sizeof(int))) {
				return -EFAULT;
			}
			led_off(data);
			break;

		default:
			printk("devtest: unknown command\n");
			ret = -EINVAL;
			break;
	}

	return ret;
}



static ssize_t device_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos)
{
	ssize_t rlen; 


	rlen = MAX_BUF;
	if(rlen > count) {
		rlen = count;
	}
	if(copy_to_user(buf, rbuf, rlen)) {
		return -EFAULT;
	}
	printk("devtest: read %ld bytes\n", rlen);

	return rlen;
}

static ssize_t device_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos)
{
	ssize_t wlen;

	wlen = MAX_BUF;
	if(wlen > count) {
		wlen = count;
	}
	if(copy_from_user(wbuf, buf, wlen)) {
		return -EFAULT;
	}
	printk("devtest: wrote %ld bytes\n", wlen);

	return wlen;
}

static int device_open(struct inode *inode, struct file *filp)
{

	return 0;
}

static int device_release(struct inode *inode, struct file *filp)
{

	return 0;
}

static const struct file_operations my_fops = {
	.owner          = THIS_MODULE,
	.open           = device_open,
	.release        = device_release,
	.read           = device_read,
	.write          = device_write,
	.unlocked_ioctl = device_ioctl,
};



#if CONF_DT
static const struct of_device_id my_pdev_of_match[] = {
	{ .compatible = "my-pdev", },
	{ },
};
MODULE_DEVICE_TABLE(of, my_pdev_of_match);
#endif

static int driver_probe(struct platform_device *pdev)
{
	int ret, i;
	struct resource *res;

	pr_info("devtest: driver_probe\n");

	devt = MKDEV(device_major, device_minor_start);
	ret = register_chrdev_region(devt, device_minor_count, "my_device");
	if (ret < 0) {
		pr_err("devtest: can't get major %d\n", device_major);
		return ret;
	}

	my_cdev = cdev_alloc();
	if (!my_cdev) {
		pr_err("devtest: cdev_alloc failed\n");
		ret = -ENOMEM;
		goto err_unreg_chrdev;
	}
	my_cdev->ops = &my_fops;
	my_cdev->owner = THIS_MODULE;

	for (i = 0; i < MAX_BUF; i++) {
		rbuf[i] = 'A' + i;
		wbuf[i] = 0;
	}

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		pr_err("devtest: missing IO resource\n");
		ret = -ENODEV;
		goto err_put_cdev;
	}
	io_phy_base = res->start;
	io_phy_size = resource_size(res);

	res = platform_get_resource(pdev, IORESOURCE_MEM, 1);
	if (!res) {
		pr_err("devtest: missing RIO resource\n");
		ret = -ENODEV;
		goto err_put_cdev;
	}
	rio_phy_base = res->start;
	rio_phy_size = resource_size(res);

	res = platform_get_resource(pdev, IORESOURCE_MEM, 2);
	if (!res) {
		pr_err("devtest: missing PADS resource\n");
		ret = -ENODEV;
		goto err_put_cdev;
	}
	pads_phy_base = res->start;
	pads_phy_size = resource_size(res);

	io_base = (unsigned long)ioremap(io_phy_base, io_phy_size);
	if (!io_base) {
		pr_err("devtest: ioremap error for io (phys=0x%llx)\n",
		       (unsigned long long)io_phy_base);
		ret = -EIO;
		goto err_put_cdev;
	}

	if (!rio_phy_base) {
		pr_err("devtest: rio_phy_base is 0\n");
		ret = -ENXIO;
		goto err_unmap_io;
	}

	rio_base = (unsigned long)ioremap(rio_phy_base, rio_phy_size);
	if (!rio_base) {
		pr_err("devtest: ioremap error for rio (phys=0x%llx, size=0x%llx)\n",
		       (unsigned long long)rio_phy_base, (unsigned long long)rio_phy_size);
		ret = -EIO;
		goto err_unmap_io;
	}
	pr_info("devtest: rio mapped phys=0x%llx size=0x%llx -> virt=0x%lx\n",
	        (unsigned long long)rio_phy_base, (unsigned long long)rio_phy_size, rio_base);

	pads_base = (unsigned long)ioremap(pads_phy_base, pads_phy_size);
	if (!pads_base) {
		pr_err("devtest: ioremap error for pads (phys=0x%llx)\n",
		       (unsigned long long)pads_phy_base);
		ret = -EIO;
		goto err_unmap_rio;
	}

	led_init();

	ret = cdev_add(my_cdev, devt, device_minor_count);
	if (ret) {
		pr_err("devtest: can't add cdev %d (ret=%d)\n", devt, ret);
	}

	return 0;

err_unmap_rio:
	iounmap((void __iomem *)rio_base);
	rio_base = 0;
err_unmap_io:
	iounmap((void __iomem *)io_base);
	io_base = 0;
err_put_cdev:
	kobject_put(&my_cdev->kobj);
	my_cdev = NULL;
err_unreg_chrdev:
	unregister_chrdev_region(devt, device_minor_count);
	return ret;
}

static int driver_remove(struct platform_device *pdev)
{
	printk("devtest: device_exit\n");

	iounmap((void *)pads_base);
	iounmap((void *)rio_base);
	iounmap((void *)io_base);

#if CONF_REQUEST_MEM_REGION_EN
	release_mem_region(pads_phy_base, pads_phy_size);
	release_mem_region(rio_phy_base, rio_phy_size);
	release_mem_region(io_phy_base, io_phy_size);
#endif

	cdev_del(my_cdev);
	unregister_chrdev_region(devt, device_minor_count);

	return 0;
}

#if CONF_DT
#else
static void my_release_device(struct device *dev)
{
	printk("devtest: my_release_device\n");
};

static struct resource my_resources[] = {
	[0] = {
		.start  = IO_PHY_BASE,
		.end    = IO_PHY_BASE + IO_PHY_SIZE - 1,
		.flags  = IORESOURCE_MEM,
	},
	[1] = {
		.start  = RIO_PHY_BASE,
		.end    = RIO_PHY_BASE + RIO_PHY_SIZE - 1,
		.flags  = IORESOURCE_MEM,
	},
	[2] = {
		.start  = PADS_PHY_BASE,
		.end    = PADS_PHY_BASE + PADS_PHY_SIZE - 1,
		.flags  = IORESOURCE_MEM,
	},
};

static struct my_platform_config my_config = {
	.led_status = 0,
};

struct platform_device my_platform_device = {
	.name           = DEVICE_NAME,
	.id             = 0,
	.num_resources  = ARRAY_SIZE(my_resources),
	.resource       = my_resources,
	.dev    = {
		.platform_data  = &my_config,
		.release        = my_release_device,
	},
};
#endif

static int driver_suspend(struct platform_device *pdev, pm_message_t pm)
{
	return 0;
}

static int driver_resume(struct platform_device *pdev)
{
	return 0;
}

static struct platform_driver my_platform_driver = {
	.probe          = driver_probe,
	.remove         = driver_remove,
	.suspend        = driver_suspend,
	.resume         = driver_resume,
	.driver         = {
		.name   = DEVICE_NAME,
		.owner  = THIS_MODULE,
#if CONF_DT
		.of_match_table = my_pdev_of_match,
#endif
	},
};

static int __init platform_device_init(void)
{
	int ret;

	printk("devtest: device_init\n");

#if CONF_DT
	ret = platform_driver_register(&my_platform_driver);
	if(ret) {
		printk("platform_driver_register failed (ret=%d)\n", ret);
	}
#else
	ret = platform_device_register(&my_platform_device);
	if(ret) {
		printk("platform_device_register failed (ret=%d)\n", ret);
		return ret;
	}

	ret = platform_driver_register(&my_platform_driver);
	if(ret) {
		platform_device_unregister(&my_platform_device);
		printk("platform_driver_register failed (ret=%d)\n", ret);
	}
#endif

	return ret;
}

static void __exit platform_device_exit(void)
{
	printk("devtest: platform_device_exit\n");

	platform_driver_unregister(&my_platform_driver);
#if CONF_DT
#else
	platform_device_unregister(&my_platform_device);
#endif
}

module_init(platform_device_init);
module_exit(platform_device_exit);

MODULE_LICENSE("GPL");

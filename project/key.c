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

#include "my_ioctl.h"

#define MAX_BUF 26

static unsigned int device_major = 120;
static unsigned int device_minor_start = 12;
static unsigned int device_minor_count = 1;
static dev_t devt;
static struct cdev *my_cdev;

static char rbuf[MAX_BUF];
static char wbuf[MAX_BUF];

#define RP1_PERI_BASE		0x1f00000000UL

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


#define GPIO_BASE 569
#define TRIGGER_KEY 21
#define MAIN_KEY 19
int Trigger_key;
int Main_key;
static int Trigger_key_irq_enabled = 0;
static int Main_key_irq_enabled = 0;

static int Trigger_irq;
static int Main_irq;

static irqreturn_t key_thread_fn(int irq, void *dev_id)
{
	(void)irq;
	(void)dev_id;
	return IRQ_HANDLED;
}

static void key_interrupt_init(void)
{
	void __iomem *trig_pad = (void __iomem *)(pads_base + PADS_GPIOn(TRIGGER_KEY));
	void __iomem *main_pad = (void __iomem *)(pads_base + PADS_GPIOn(MAIN_KEY));


	iowrite32((ioread32(trig_pad) & ~(1U << 7)) | (1U << 6) | (1U << 3), trig_pad);
	iowrite32((ioread32(main_pad) & ~(1U << 7)) | (1U << 6) | (1U << 3), main_pad);
}



static long device_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int ret = 0;

	switch(cmd) {
		case MY_IOCTL_CMD_TRIGGER_IRQ_EN:
		if (!Trigger_key_irq_enabled) {
			enable_irq(Trigger_irq);
			Trigger_key_irq_enabled = 1;
		}
		break;
	case MY_IOCTL_CMD_TRIGGER_IRQ_DIS:
		if (Trigger_key_irq_enabled) {
			disable_irq(Trigger_irq);
			Trigger_key_irq_enabled = 0;
		}
		break;
	case MY_IOCTL_CMD_MAIN_IRQ_EN:
		if (!Main_key_irq_enabled) {
			enable_irq(Main_irq);
			Main_key_irq_enabled = 1;
		}
		break;
	case MY_IOCTL_CMD_MAIN_IRQ_DIS:
		if (Main_key_irq_enabled) {
			disable_irq(Main_irq);
			Main_key_irq_enabled = 0;
		}
		break;

		case MY_IOCTL_CMD_RETURN_TIRGGER_KEY_VALUE: {
			uint32_t rio_in = ioread32((void __iomem *)(rio_base + 0x08));
			uint8_t pressed = (((rio_in >> TRIGGER_KEY) & 0x1U) == 0U) ? 1U : 0U;

			if (copy_to_user((void __user *)arg, &pressed, sizeof(pressed))) {
				return -EFAULT;
			}
			break;
		}
		case MY_IOCTL_CMD_RETURN_MAIN_KEY_VALUE: {
			uint32_t rio_in = ioread32((void __iomem *)(rio_base + 0x08));
			uint8_t pressed = (((rio_in >> MAIN_KEY) & 0x1U) == 0U) ? 1U : 0U;

			if (copy_to_user((void __user *)arg, &pressed, sizeof(pressed))) {
				return -EFAULT;
			}
			break;
		}

		
		
		default:
			printk("key: unknown command\n");
			ret = -EINVAL;
			break;
	}

	return ret;
}

static ssize_t device_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos)
{
	ssize_t rlen; 

	printk("key: device_read (minor = %d)\n", iminor(filp->f_path.dentry->d_inode));
	rlen = MAX_BUF;
	if(rlen > count) {
		rlen = count;
	}
	if(copy_to_user(buf, rbuf, rlen)) {
		return -EFAULT;
	}
	printk("key: read %ld bytes\n", rlen);

	return rlen;
}

static ssize_t device_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos)
{
	ssize_t wlen;

	printk("key: device_write (minor = %d)\n", iminor(filp->f_path.dentry->d_inode));
	wlen = MAX_BUF;
	if(wlen > count) {
		wlen = count;
	}
	if(copy_from_user(wbuf, buf, wlen)) {
		return -EFAULT;
	}
	printk("key: wrote %ld bytes\n", wlen);

	return wlen;
}

static int device_open(struct inode *inode, struct file *filp)
{
	printk("key: device_open (minor = %d)\n", iminor(inode));
	return 0;
}

static int device_release(struct inode *inode, struct file *filp)
{
	printk("key: device_release\n");
	return 0;
}


static const struct file_operations my_fops = {
	.owner = THIS_MODULE,
	.open = device_open,
	.release = device_release,
	.read = device_read,
	.write = device_write,
	.unlocked_ioctl = device_ioctl,
};

irqreturn_t key_isr(int irq, void *dev_id)
{
	static int count = 0;
	printk("key: %s: count = %d\n", __FUNCTION__, ++count);
	return IRQ_WAKE_THREAD;
}

static int __init device_init(void)
{
	int ret, i;

	printk("key: device_init\n");

	devt = MKDEV(device_major, device_minor_start);
	ret = register_chrdev_region(devt, device_minor_count, "my_device");
	if(ret < 0) {
		printk("key: can't get major %d\n", device_major);
		goto err0;
	}

	my_cdev = cdev_alloc();
	if (!my_cdev) {
		printk(KERN_ERR "key: cdev_alloc failed\n");
		ret = -ENOMEM;
		goto err1;
	}
	my_cdev->ops = &my_fops;
	my_cdev->owner = THIS_MODULE;
	ret = cdev_add(my_cdev, devt, device_minor_count);
	if(ret) {
		printk("key: can't add device %d\n", devt);
		goto err1;
	}

	/* init buffers */
	for(i=0; i<MAX_BUF; i++) rbuf[i] = 'A' + i;
	for(i=0; i<MAX_BUF; i++) wbuf[i] = 0;

	io_base = (unsigned long)ioremap(IO_PHY_BASE, IO_PHY_SIZE);
	if (!io_base) {
		printk(KERN_ERR "key: ioremap io failed\n");
		ret = -EIO;
		goto err5;
	}

	rio_base = (unsigned long)ioremap(RIO_PHY_BASE, RIO_PHY_SIZE);
	if (rio_base == 0) {
		printk("key: ioremap error\n");
		ret = -EIO;
		goto err6;
	}

	pads_base = (unsigned long)ioremap(PADS_PHY_BASE, PADS_PHY_SIZE);
	if (pads_base == 0) {
		printk("key: ioremap error\n");
		ret = -EIO;
		goto err7;
	}
	key_interrupt_init();

	Trigger_key = GPIO_BASE + TRIGGER_KEY;
	Trigger_irq = gpio_to_irq(Trigger_key);
	if (Trigger_irq < 0) {
		printk("key: failed to map Trigger_irq (%d)\n", Trigger_irq);
		ret = Trigger_irq;
		goto err8;
	}
	if (request_threaded_irq(Trigger_irq, NULL, key_thread_fn,
				 IRQF_TRIGGER_FALLING | IRQF_ONESHOT,
				 "Trigger_key_int", &Trigger_key)) {
		printk("key: Trigger IRQ %d is not free\n", Trigger_irq);
		ret = -EIO;
		goto err8;
	}
	Trigger_key_irq_enabled = 1;

	Main_key = GPIO_BASE + MAIN_KEY;
	Main_irq = gpio_to_irq(Main_key);
	if (Main_irq < 0) {
		printk("key: failed to map Main_irq (%d)\n", Main_irq);
		ret = Main_irq;
		goto err_free_trig;
	}
	if (request_threaded_irq(Main_irq, NULL, key_thread_fn,
				 IRQF_TRIGGER_FALLING | IRQF_ONESHOT,
				 "Main_key_int", &Main_key)) {
		printk("key: Main IRQ %d is not free\n", Main_irq);
		ret = -EIO;
		goto err_free_trig;
	}
	Main_key_irq_enabled = 1;

	return 0;

err_free_trig:
	free_irq(Trigger_irq, &Trigger_key);
	Trigger_key_irq_enabled = 0;
err8:
	iounmap((void __iomem *)pads_base);
err7:
	iounmap((void __iomem *)rio_base);
err6:
	iounmap((void __iomem *)io_base);
err5:
	cdev_del(my_cdev);
err1:
	unregister_chrdev_region(devt, device_minor_count);
err0:
	return ret;
}

static void __exit device_exit(void)
{
	printk("key: device_exit\n");

	if (Main_irq > 0) {
		free_irq(Main_irq, &Main_key);
		Main_key_irq_enabled = 0;
	}
	if (Trigger_irq > 0) {
		free_irq(Trigger_irq, &Trigger_key);
		Trigger_key_irq_enabled = 0;
	}

	if (pads_base)
		iounmap((void __iomem *)pads_base);
	if (rio_base)
		iounmap((void __iomem *)rio_base);
	if (io_base)
		iounmap((void __iomem *)io_base);

	if (my_cdev)
		cdev_del(my_cdev);
	unregister_chrdev_region(devt, device_minor_count);
}

module_init(device_init);
module_exit(device_exit);

MODULE_LICENSE("GPL");

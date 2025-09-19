#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/string.h>
#include <linux/version.h>
#include <linux/jiffies.h>
#include <linux/cpu.h>
#include <linux/utsname.h>
#include <linux/mm.h>
#include <linux/string.h>
#include <asm/processor.h>
#include <linux/slab.h>

/*scull data system writer*/
/*Doesn't use the scull memory architecture*/
/*We wont be using the scull complex memory structure use simple buffer*/
/*Device name : /dev/hwinfo*/
/*cat /dev/hwinfo/ will print the kernel version then the uptime and the memory*/
/*TODO:Implement for CPU info logic */

#define INFO_SIZE 2048
static dev_t dev_num;
static struct class *hwinfo_class; 

struct hwinfo_device
{
    char buffer[INFO_SIZE];
    struct cdev cdev;
};
static struct hwinfo_device hwinfo_dev;

static int hwinfo_open(struct inode *inode, struct file *file);
static int hwinfo_release(struct inode *inode, struct file *file);
static ssize_t hwinfo_read(struct file *file, char __user *buf,size_t count,loff_t *f_pos);

static int hwinfo_open(struct inode *inode, struct file *file) 
{
    printk(KERN_INFO "HWINFO: Device opened.\n");
    return 0;   
}

static int hwinfo_release(struct inode *inode, struct file *file) {
    printk(KERN_INFO "HWINFO: Device closed.\n");
    return 0;
}

static ssize_t hwinfo_read(struct file *file, char __user *buf,size_t count,loff_t *f_pos)
{
    size_t len = 0;
    char *temp_buf;
    struct sysinfo i;
    unsigned long uptime_seconds;

    /* Only allow one read (like /proc files) */
    if (*f_pos != 0)
        return 0;

    /* Allocate buffer on the heap instead of stack */
    temp_buf = kmalloc(INFO_SIZE, GFP_KERNEL);
    if (!temp_buf)
        return -ENOMEM;


    len = scnprintf(temp_buf, INFO_SIZE,
                    "Kernel Version: %s\n", utsname()->release);

    uptime_seconds = jiffies_to_msecs(jiffies) / 1000;
    len += scnprintf(temp_buf + len, INFO_SIZE - len,
                     "Uptime: %lu seconds\n", uptime_seconds);

    si_meminfo(&i);
    len += scnprintf(temp_buf + len, INFO_SIZE - len,
                     "Total RAM: %lu KB\n", i.totalram * (i.mem_unit / 1024));
    len += scnprintf(temp_buf + len, INFO_SIZE - len,
                     "Free RAM: %lu KB\n", i.freeram * (i.mem_unit / 1024));
    len += scnprintf(temp_buf + len, INFO_SIZE - len,
                     "CPU Info: IN DEVEL COMPLEX\n");

    if (count < len)
        len = count;

    if (copy_to_user(buf, temp_buf, len)) {
        kfree(temp_buf);
        return -EFAULT;
    }
    
    *f_pos = len;
    kfree(temp_buf);
    return len;
}

static struct file_operations hwinfo_fops= {   
    .owner = THIS_MODULE,
    .open = hwinfo_open,   
    .release = hwinfo_release,   
    .read = hwinfo_read 
};

static int  hwinfo_init(void) {
    int ret;
    ret = alloc_chrdev_region(& dev_num,0,1,"hwinfo");
    if(ret<0)
    {
        printk(KERN_ALERT,"Device not registered\n");
        return ret;
    }
    
    cdev_init(&hwinfo_dev.cdev, &hwinfo_fops);
    hwinfo_dev.cdev.owner = THIS_MODULE;
    
    ret = cdev_add(&hwinfo_dev.cdev, dev_num, 1);
    if (ret < 0) {
        printk(KERN_ERR "Failed to add cdev\n");
        goto fail_cdev;
    }
    //class creation
    hwinfo_class = class_create("hwinfo");
    if (IS_ERR(hwinfo_class)) {
        ret = PTR_ERR(hwinfo_class);
        printk(KERN_ERR "Failed to create class\n");
        goto fail_class;
    }
    
    device_create(hwinfo_class,NULL,dev_num,NULL,"hwinfo");

    printk(KERN_ALERT "Loaded HWINFO!\n");
    return 0;

    //write error handling codes
    fail_class:
        cdev_del(&hwinfo_dev.cdev);
    fail_cdev:
        unregister_chrdev_region(dev_num, 1);
        return ret;
}

static void  hwinfo_exit(void) {
    device_destroy(hwinfo_class, dev_num);
    class_destroy(hwinfo_class);

    cdev_del(&hwinfo_dev.cdev);

    unregister_chrdev_region(dev_num, 1);
    printk(KERN_ALERT "Bye, world!\n");
}

module_init(hwinfo_init);
module_exit(hwinfo_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Mahit James <mahitgeozujames@gmail.com>");
MODULE_DESCRIPTION("System_Info_Reader");
MODULE_VERSION("0.1");
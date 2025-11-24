#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/string.h>
#include <linux/jiffies.h>
#include <linux/utsname.h>
#include <linux/mm.h>
#include <linux/slab.h>

/* Define quantum and qset sizes */ 
#define SCULL_QUANTUM 4000
#define SCULL_QSET    1000

/* Forward declarations */
struct scull_hwinfo_dev;
struct scull_qset;

static int scull_hwinfo_open(struct inode*inode,struct file*file);
static int scull_hwinfo_release(struct inode*inode,struct file*file);
static ssize_t scull_hwinfo_read(struct file *file, char __user *buf,size_t count,loff_t *f_pos);
int scull_trim(struct scull_hwinfo_dev *dev);
static int scull_fill_item(struct scull_hwinfo_dev *dev);

static dev_t dev_num;
static struct class *scull_hwinfo_class;

struct scull_qset {
    void **data;
    struct scull_qset *next;
};

struct scull_hwinfo_dev {
    struct scull_qset *data;  /* Pointer to first quantum set */
    int quantum;              /* The current quantum size */
    int qset;                 /* The current array size */
    unsigned long size;       /* Amount of data stored here */
    struct cdev cdev;         /* Char device structure */
};

/* Our single device instance */
static struct scull_hwinfo_dev scull_hwinfo_device;

// FIX: Moved the file_operations struct before scull_hwinfo_init where it is used.
struct file_operations scull_hwinfo_fops = {
    .owner = THIS_MODULE,
    .read = scull_hwinfo_read,
    .open = scull_hwinfo_open,
    .release = scull_hwinfo_release,
};

int scull_trim(struct scull_hwinfo_dev *dev)
{
    struct scull_qset *dptr, *next;
    int qset = dev->qset;
    int i;

    for (dptr = dev->data; dptr; dptr = next) {
        if (dptr->data) {
            for (i = 0; i < qset; i++)
                kfree(dptr->data[i]);
            kfree(dptr->data);
            dptr->data = NULL;
        }
        next = dptr->next;
        kfree(dptr);
    }
    dev->size = 0;
    dev->quantum = SCULL_QUANTUM;
    dev->qset = SCULL_QSET;
    dev->data = NULL;
    return 0;
}

static int scull_fill_item(struct scull_hwinfo_dev *dev)
{
    struct scull_qset *dptr;
    int quantum = dev->quantum;
    int qset = dev->qset;
    char *temp_buf, *p;
    unsigned long uptime_seconds;
    struct sysinfo i;
    int total_len = 0, len = 0; // FIX: Removed duplicate declaration

    temp_buf = kzalloc(quantum, GFP_KERNEL);
    if (!temp_buf) return -ENOMEM;
    p = temp_buf;

    len = scnprintf(p, quantum, "Kernel Version: %s\n", utsname()->release);
    p += len; total_len += len;

    uptime_seconds = jiffies_to_msecs(jiffies) / 1000;
    len = scnprintf(p, quantum - total_len, "Uptime: %lu seconds\n", uptime_seconds);
    p += len; total_len += len;

    si_meminfo(&i);
    len = scnprintf(p, quantum - total_len, "Total RAM: %lu KB\n", i.totalram * (i.mem_unit / 1024));
    p += len; total_len += len;

    len = scnprintf(p, quantum - total_len, "Free RAM: %lu KB\n", i.freeram * (i.mem_unit / 1024));
    p += len; total_len += len;

    // FIX: Crucial step - Update the device size.
    dev->size = total_len;
    p = temp_buf; // Reset pointer to start of temp buffer

    dptr = dev->data = kmalloc(sizeof(struct scull_qset), GFP_KERNEL);
    if (!dptr) goto out_fail;
    memset(dptr, 0, sizeof(struct scull_qset));

    dptr->data = kmalloc(qset * sizeof(char *), GFP_KERNEL);
    if (!dptr->data) goto out_fail;
    memset(dptr->data, 0, qset * sizeof(char *));

    dptr->data[0] = kmalloc(quantum, GFP_KERNEL);
    if (!dptr->data[0]) goto out_fail;

    // FIX: Crucial step - Copy the formatted data into our quantum.
    memcpy(dptr->data[0], p, total_len);

    printk(KERN_INFO "hwinfo: Populated device with %d bytes of data\n", total_len);

    kfree(temp_buf);
    return 0;

out_fail:
    printk(KERN_ERR "hwinfo: Failed to allocate memory for data\n");
    scull_trim(dev);
    kfree(temp_buf);
    return -ENOMEM;
}

static int scull_hwinfo_open(struct inode*inode,struct file*file)
{
    struct scull_hwinfo_dev *dev = &scull_hwinfo_device;
    file->private_data = dev; // FIX: Changed filp to file.

    if (dev->size == 0) {
        if (scull_fill_item(dev)) {
            return -ENOMEM; // FIX: Return negative error code.
        }
    }

    printk(KERN_INFO "Scull device opened\n");
    return 0;
}

static int scull_hwinfo_release(struct inode*inode,struct file*file)
{
    printk(KERN_INFO "Scull device closed\n");
    return 0;
}

// FIX: Removed the duplicate/nested function definition.
static ssize_t scull_hwinfo_read(struct file *file, char __user *buf, size_t count, loff_t *f_pos)
{
    struct scull_hwinfo_dev *dev = file->private_data;
    struct scull_qset *dptr;
    int quantum = dev->quantum, qset = dev->qset;
    int itemsize = quantum * qset;
    int item, s_pos, q_pos, rest;
    ssize_t retval = 0;

    if (*f_pos >= dev->size) {
        goto out;
    }
    if (*f_pos + count > dev->size) {
        count = dev->size - *f_pos;
    }

    item = (long)*f_pos / itemsize;
    rest = (long)*f_pos % itemsize;
    s_pos = rest / quantum;
    q_pos = rest % quantum;

    dptr = dev->data;
    while (item > 0) {
        dptr = dptr->next;
        item--;
    }

    while (count > 0) {
        if (!dptr || !dptr->data || !dptr->data[s_pos]) {
            goto out;
        }

        int available_in_quantum = quantum - q_pos;
        int to_read = min_t(int, count, available_in_quantum);

        if (copy_to_user(buf, dptr->data[s_pos] + q_pos, to_read)) {
            retval = -EFAULT;
            goto out;
        }

        *f_pos += to_read;
        buf += to_read;
        count -= to_read;
        retval += to_read;

        q_pos = 0;
        s_pos++;
        if (s_pos == qset) {
            s_pos = 0;
            dptr = dptr->next;
        }
    }

out:
    return retval;
}

static int __init scull_hwinfo_init(void)
{
    int ret;
    ret = alloc_chrdev_region(&dev_num, 0, 1, "scull_hwinfo");
    if(ret < 0) {
        printk(KERN_ALERT "Device not registered\n");
        return ret;
    }

    scull_hwinfo_device.quantum = SCULL_QUANTUM;
    scull_hwinfo_device.qset = SCULL_QSET;
    scull_hwinfo_device.size = 0;
    scull_hwinfo_device.data = NULL;

    cdev_init(&scull_hwinfo_device.cdev, &scull_hwinfo_fops);
    scull_hwinfo_device.cdev.owner = THIS_MODULE;

    ret = cdev_add(&scull_hwinfo_device.cdev, dev_num, 1);
    if (ret < 0) {
        printk(KERN_ERR "Failed to add cdev\n");
        goto fail_cdev;
    }

    scull_hwinfo_class = class_create("hwinfo");
    if (IS_ERR(scull_hwinfo_class)) {
        ret = PTR_ERR(scull_hwinfo_class);
        printk(KERN_ERR "Failed to create class\n");
        goto fail_class;
    }

    device_create(scull_hwinfo_class, NULL, dev_num, NULL, "hwinfo");

    printk(KERN_INFO "Loaded HWINFO driver!\n");
    return 0;

fail_class:
    cdev_del(&scull_hwinfo_device.cdev);
fail_cdev:
    unregister_chrdev_region(dev_num, 1);
    return ret;
}

static void __exit scull_hwinfo_exit(void)
{
    scull_trim(&scull_hwinfo_device);
    device_destroy(scull_hwinfo_class, dev_num);
    class_destroy(scull_hwinfo_class);
    cdev_del(&scull_hwinfo_device.cdev);
    unregister_chrdev_region(dev_num, 1);
    printk(KERN_INFO "Unloaded HWINFO driver!\n");
}

module_init(scull_hwinfo_init);
module_exit(scull_hwinfo_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Mahit James <mahitgeozujames@gmail.com>");
MODULE_DESCRIPTION("Scull driver structure hwinfo");
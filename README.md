# Linux Character Driver Experiments 🧪

## About This Project

This repository contains my experimental work in writing Linux kernel modules, specifically focusing on character drivers. This project serves as a learning ground for understanding the fundamentals of kernel development, with the ultimate goal of creating a driver for a real hardware IMU sensor.

The driver, named `hwinfo`, is a simple character device that provides basic system information when read.

---

## Implementations Included 📚

This repository contains two different implementations of the same `hwinfo` device to demonstrate different memory management techniques:

* **`scull_hwinfo.c`**: A robust implementation based on the `scull` (Simple Character Utility for Loading Localities) memory structure from the classic book, *Linux Device Drivers, 3rd Edition*. This version allocates persistent memory to store the system info, making it efficient for multiple reads.
* **`hwinfo.c`**: A more straightforward implementation that uses a temporary buffer allocated with `kmalloc` inside the `read` function itself. This approach is less efficient but can be easier to understand for beginners.

---

## How to Use ⚙️

Follow these steps to compile and run the driver. The instructions will use the `scull_hwinfo.c` implementation as the example.

### Prerequisites

You'll need `make`, `gcc`, and the kernel headers for your specific kernel version. You can usually install these with your distribution's package manager.

```bash
# On Debian/Ubuntu
sudo apt update
sudo apt install make gcc linux-headers-$(uname -r)
```

### 1. Compilation

A `Makefile` is included. To compile the driver, simply run `make`:

```bash
make
```

This will create the kernel object files, `scull_hwinfo.ko` and `simple_hwinfo.ko`.

### 2. Loading the Driver (Module Insertion)

Use the `insmod` command to load the driver into the kernel. This requires root privileges.

```bash
sudo insmod scull_hwinfo.ko
```

You can verify that the module is loaded by checking the kernel logs with `dmesg` or listing loaded modules with `lsmod | grep scull`.

### 3. Creating the Device File

When the module is loaded, it's assigned a unique "major number" by the kernel. You need this number to create the special device file in `/dev` that user-space programs can interact with.

First, find the major number:

```bash
# Look for your driver's name in /proc/devices
cat /proc/devices | grep "scull_hwinfo"
```

You should see an output like `234 scull_hwinfo`. The number (e.g., `234`) is your major number.

Now, use the `mknod` command to create the device file. Replace `234` with the major number you found.

```bash
# sudo mknod <path_to_file> <type> <major> <minor>
sudo mknod /dev/hwinfo c 234 0
```

### 4. Reading from the Device

Now you can read from the device file just like a regular text file using the `cat` command:

```bash
cat /dev/hwinfo
```

You should see an output similar to this:

```
Kernel Version: 5.15.0-83-generic
Uptime: 12345 seconds
Total RAM: 8064508 KB
Free RAM: 2456780 KB
```

### 5. Unloading the Driver

When you're finished, you should clean up by unloading the module and removing the device file.

```bash
# Unload the module from the kernel
sudo rmmod scull_hwinfo

# Remove the device file
sudo rm /dev/hwinfo
```

---

## Future Work

* Adapt the driver framework to communicate with a real IMU sensor over an I2C or SPI bus.
* Implement `ioctl` for sensor configuration (e.g., setting sample rate).
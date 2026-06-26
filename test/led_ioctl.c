/*
 * led_ioctl.c — GPIO ioctl 控制 LED（替代 sysfs 方式）
 *
 * 相比 sysfs 的优势：
 *   sysfs: echo "1" > /sys/class/gpio/gpio120/value  ← 每次 open/write/close
 *   ioctl: ioctl(fd, GPIOHANDLE_SET_LINE_VALUES_IOCTL, &data)  ← 一次 open，多次 ioctl
 *
 * 适用场景：高频控制（如 PWM 呼吸灯）时 ioctl 性能更好
 *
 * 接线：LED0(GPIO120) / LED1(GPIO121) / LED2(GPIO123) / LED3(GPIO124)
 *       都在 gpiochip3（GPIOs 96-127）上
 *
 * 编译：aarch64-linux-gnu-gcc -o led_ioctl.out led_ioctl.c
 * 运行：./led_ioctl.out
 */

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/gpio.h>

/* LED GPIO 编号（绝对编号） */
#define LED0_GPIO  120
#define LED1_GPIO  121
#define LED2_GPIO  123
#define LED3_GPIO  124

/* gpiochip3 的基地址（从 /sys/kernel/debug/gpio 查到） */
#define GPIOCHIP_BASE  96
#define GPIO_DEV       "/dev/gpiochip3"

/* 把绝对 GPIO 号转为芯片内偏移 */
#define GPIO_OFFSET(gpio)  ((gpio) - GPIOCHIP_BASE)

/* ═══════════════════════════════════════════
 * LED 初始化：申请 GPIO 句柄
 *
 * 类比 sysfs 的 export + direction=out
 * ═══════════════════════════════════════════ */
static int led_init(int gpio, int *handle_fd)
{
    struct gpiohandle_request req = {0};
    int fd;

    /* 打开 gpiochip 设备 */
    fd = open(GPIO_DEV, O_RDWR);
    if (fd < 0) {
        perror("open gpiochip");
        return -1;
    }

    /* 申请 GPIO 为输出模式 */
    req.lineoffsets[0] = GPIO_OFFSET(gpio);
    req.flags = GPIOHANDLE_REQUEST_OUTPUT;
    req.lines = 1;

    if (ioctl(fd, GPIO_GET_LINEHANDLE_IOCTL, &req) < 0) {
        perror("ioctl get line handle");
        close(fd);
        return -1;
    }

    *handle_fd = req.fd;   /* 这个 fd 用来控制电平 */
    close(fd);             /* gpiochip 设备可以关了，线句柄还在 */
    return 0;
}

/* ═══════════════════════════════════════════
 * 控制 LED 亮灭
 * ═══════════════════════════════════════════ */
static void led_ctrl(int handle_fd, int on)
{
    struct gpiohandle_data data = {0};

    data.values[0] = on ? 1 : 0;
    ioctl(handle_fd, GPIOHANDLE_SET_LINE_VALUES_IOCTL, &data);
}

/* ═══════════════════════════════════════════
 * 释放 GPIO 句柄
 * ═══════════════════════════════════════════ */
static void led_deinit(int handle_fd)
{
    if (handle_fd >= 0) {
        led_ctrl(handle_fd, 0);  /* 关闭 LED */
        close(handle_fd);
    }
}

int main(void)
{
    int fd_led0, fd_led1;

    printf("GPIO ioctl LED 测试\n");
    printf("控制 LED0(GPIO120) 和 LED1(GPIO121)\n\n");

    /* 初始化两个 LED */
    if (led_init(LED0_GPIO, &fd_led0) < 0) {
        printf("LED0 初始化失败\n");
        return 1;
    }
    if (led_init(LED1_GPIO, &fd_led1) < 0) {
        printf("LED1 初始化失败\n");
        return 1;
    }
    printf("LED0 和 LED1 已初始化（ioctl 方式）\n");

    /* 交替闪烁 5 次 */
    for (int i = 0; i < 5; i++) {
        printf("💡 LED0 亮, LED1 灭\n");
        led_ctrl(fd_led0, 1);
        led_ctrl(fd_led1, 0);
        sleep(1);

        printf("💡 LED0 灭, LED1 亮\n");
        led_ctrl(fd_led0, 0);
        led_ctrl(fd_led1, 1);
        sleep(1);
    }

    /* 测试完毕，关闭所有 */
    led_ctrl(fd_led0, 0);
    led_ctrl(fd_led1, 0);

    led_deinit(fd_led0);
    led_deinit(fd_led1);

    printf("\n测试完成，GPIO 已释放\n");
    return 0;
}

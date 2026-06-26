/*
 * LED 控制模块
 *
 * 基于 RK3568 GPIO sysfs 方式控制四颗LED
 * GPIO120/121/123/124 -> LED0/LED1/LED2/LED3
 *
 * led_ctrl(-1, on) 可同时控制所有LED（用于初始化/清理）
 */

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>

/* LED GPIO 路径表（按 id 索引） */
static const char *led_path[] = {
	"/sys/class/gpio/gpio120/value",	/* LED0 */
	"/sys/class/gpio/gpio121/value",	/* LED1 */
	"/sys/class/gpio/gpio123/value",	/* LED2 */
	"/sys/class/gpio/gpio124/value",	/* LED3 */
};

#define LED_NUM		(sizeof(led_path) / sizeof(led_path[0]))

/*
 * led_init - 初始化所有LED GPIO
 *
 * 每个LED需要两步：
 * 1. export GPIO（已export过会返回错误，忽略）
 * 2. 设为输出方向
 */
void led_init(void)
{
	int fd;
	unsigned int i;
	const char *gpio_num[] = {"120", "121", "123", "124"};

	/* 批量 export */
	fd = open("/sys/class/gpio/export", O_WRONLY);
	if (fd != -1) {
		for (i = 0; i < LED_NUM; i++) {
			write(fd, gpio_num[i], 3);
		}
		fsync(fd);
		close(fd);
	}

	/* 批量设为输出 */
	for (i = 0; i < LED_NUM; i++) {
		char dir_path[64];

		snprintf(dir_path, sizeof(dir_path),
			 "/sys/class/gpio/gpio%s/direction", gpio_num[i]);
		fd = open(dir_path, O_WRONLY);
		if (fd != -1) {
			write(fd, "out", 3);
			fsync(fd);
			close(fd);
		}
	}
}

/*
 * led_ctrl - 控制指定LED亮灭
 * @id: 0~3=单个LED, -1=全部LED
 * @on: 1=亮, 0=灭
 */
void led_ctrl(int id, int on)
{
	int fd;
	const char *act = on ? "1" : "0";
	unsigned int i;

	if (id == -1) {
		/* 控制全部LED */
		for (i = 0; i < LED_NUM; i++) {
			fd = open(led_path[i], O_WRONLY);
			if (fd != -1) {
				write(fd, act, 1);
				fsync(fd);
				close(fd);
			}
		}
	} else if (id >= 0 && (unsigned int)id < LED_NUM) {
		/* 控制单个LED */
		fd = open(led_path[id], O_WRONLY);
		if (fd != -1) {
			write(fd, act, 1);
			fsync(fd);
			close(fd);
		}
	}
}

/*
 * led_all_off - 关闭所有LED（用于信号处理）
 */
void led_all_off(void)
{
	led_ctrl(-1, 0);
}

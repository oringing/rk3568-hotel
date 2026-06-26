/*
 * 蜂鸣器控制模块
 *
 * 基于 RK3568 GPIO sysfs 方式控制蜂鸣器
 * GPIO111 -> 蜂鸣器（高电平响，低电平停）
 *
 * 注意：
 * - 程序收到 SIGINT 时必须调用 buzz_off()，否则GPIO保持高电平蜂鸣器一直响
 * - 同一GPIO重复 export 不会报错，内核会返回 -EBUSY，忽略即可
 */

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>

#define BUZZ_GPIO	111			/* 蜂鸣器GPIO编号 */
#define BUZZ_PATH	"/sys/class/gpio/gpio111/value"	/* GPIO电平控制文件 */

/*
 * buzz_init - 初始化蜂鸣器GPIO
 *
 * 两步：1. export GPIO  2. 设为输出方向
 * 如果已经 export 过（第二次运行），export 会返回错误，忽略即可
 */
void buzz_init(void)
{
	int fd;

	/* 第一步：向内核申请导出GPIO111 */
	fd = open("/sys/class/gpio/export", O_WRONLY);
	if (fd != -1) {
		write(fd, "111", 3);
		fsync(fd);
		close(fd);
	}

	/* 第二步：设置为输出模式 */
	fd = open("/sys/class/gpio/gpio111/direction", O_WRONLY);
	if (fd != -1) {
		write(fd, "out", 3);
		fsync(fd);
		close(fd);
	}
}

/*
 * buzz_ctrl - 控制蜂鸣器开关
 * @on: 1=响, 0=停
 *
 * 通过写 /sys/class/gpio/gpio111/value 控制电平
 * 每次打开和关闭文件，避免长时间占用文件描述符
 */
void buzz_ctrl(int on)
{
	int fd;

	fd = open(BUZZ_PATH, O_WRONLY);
	if (fd != -1) {
		write(fd, on ? "1" : "0", 1);
		fsync(fd);
		close(fd);
	}
}

/*
 * buzz_off - 强制关闭蜂鸣器（信号处理时调用）
 *
 * 与 buzz_ctrl(0) 功能相同，单独命名强调其用于清理
 */
void buzz_off(void)
{
	buzz_ctrl(0);
}

/*
 * buzz_di - 嘀一声（100ms）
 *
 * 用于：成功提示（入住/退房/开门通过）
 */
void buzz_di(void)
{
	buzz_ctrl(1);
	usleep(100000);		/* 100ms */
	buzz_ctrl(0);
}

/*
 * buzz_didi - 嘀嘀两声（各100ms，间隔100ms）
 *
 * 用于：警告/操作确认提示
 */
void buzz_didi(void)
{
	buzz_ctrl(1);
	usleep(100000);
	buzz_ctrl(0);
	usleep(100000);
	buzz_ctrl(1);
	usleep(100000);
	buzz_ctrl(0);
}

/*
 * buzz_dididi - 嘀嘀嘀三声
 *
 * 用于：失败提示（未知卡/读卡失败/输入错误）
 */
void buzz_dididi(void)
{
	int i;
	for (i = 0; i < 3; i++) {
		buzz_ctrl(1);
		usleep(100000);
		buzz_ctrl(0);
		usleep(100000);
	}
}

/*
 * buzz_longdi - 长嘀一声（300ms）
 *
 * 用于：重要操作完成（续住/修改成功）
 */
void buzz_longdi(void)
{
	buzz_ctrl(1);
	usleep(300000);		/* 300ms */
	buzz_ctrl(0);
}

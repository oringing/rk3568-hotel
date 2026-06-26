/*
 * RFID 串口通信模块 — 基于老师的 RFID.c 原版代码
 *
 * 内部所有协议函数（calculate_bcc/request_card/anti_collision/
 * select_card/authenticate_key/read_block/write_block/serial_init）
 * 均原样复制自 D:\RK3568\core\RFID\RFID.c，不做任何改动。
 *
 * 仅在最外层添加：
 *   rfid_init()    — 打开串口 + 调用 serial_init
 *   rfid_deinit()  — 关闭串口
 *   rfid_read_card() — 封装 request/anti_collision/select + UID→十进制
 *   rfid_write_block() / rfid_read_block() — 公开 API 包装
 */

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <sys/types.h>
#include <sys/select.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>

#include "rfid.h"

#define SERIAL_DEVICE "/dev/ttyS0"
#define KEY_A 0x60
#define KEY_B 0x61

/* ---------- 全局缓冲区（与原始 RFID.c 完全一致）---------- */

static int g_fd = -1;
static unsigned char card_uid[4];
static unsigned char key_a_buffer[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static unsigned char write_data_buffer[16];
static unsigned char read_data_buffer[16];

/* ============= 以下全部从 RFID.c 原样复制，一行不改 ============= */

/* --- serial_init --- */
void serial_init(int fd)
{
    struct termios termios_new;             // termios = 串口配置结构体
    bzero(&termios_new, sizeof(termios_new));// 先清零，避免垃圾值

    cfmakeraw(&termios_new);                // 设为"原始模式"——逐字节收发，

    cfsetispeed(&termios_new, B9600);       // 输入波特率 9600
    cfsetospeed(&termios_new, B9600);       // 输出波特率 9600（通常同）

    termios_new.c_cflag |= CLOCAL | CREAD;  // CLOCAL=忽略modem控制线
                                            // CREAD=使能接收器

    termios_new.c_cflag &= ~CSIZE;          // 先清空数据位设置
    termios_new.c_cflag |= CS8;             // 设为 8 数据位

    termios_new.c_cflag &= ~PARENB;         // 无校验位（PARity ENable=0）
    termios_new.c_cflag &= ~CSTOPB;         // 1 位停止位（CSTOPB=0）

    termios_new.c_cc[VTIME] = 10;           // 读超时 = 1.0 秒（单位0.1秒）
    termios_new.c_cc[VMIN] = 1;             // 至少读 1 字节才返回

    tcflush(fd, TCIFLUSH);                  // 清空接收缓冲区
    if (tcsetattr(fd, TCSANOW, &termios_new))
        printf("Setting the serial failed!\n");
}

/* --- calculate_bcc --- */
unsigned char calculate_bcc(unsigned char *buf, int n)
{
    int i;
    unsigned char bcc = 0;
    for (i = 0; i < n; i++)
        bcc ^= *(buf + i);
    return (~bcc);
}

/* --- request_card --- */
int request_card(int fd)
{
    unsigned char buf_w[128], buf_r[128];
    int ret;
    fd_set fd_r;
    struct timeval timeout;

    memset(buf_w, 0, 128);
    memset(buf_r, 0, 128);
    buf_w[0] = 0x07;
    buf_w[1] = 0x82;
    buf_w[2] = 'A';
    buf_w[3] = 0x01;
    buf_w[4] = 0x52;
    buf_w[5] = calculate_bcc(buf_w, buf_w[0] - 2);
    buf_w[6] = 0x03;

    timeout.tv_sec = 300;
    timeout.tv_usec = 0;
    FD_ZERO(&fd_r);
    FD_SET(fd, &fd_r);

    write(fd, buf_w, 7);  // 发送7字节请求命令
    ret = select(fd + 1, &fd_r, NULL, NULL, &timeout);  //等待读数据
    if (ret <= 0)  //超时或无回复
        return 1;
    ret = read(fd, buf_r, 8);  // 读取8字节应答数据
    if (ret < 0)
        return 1;
    if (buf_r[2] == 0x00)
        return 0;
    return 1;
}

/* --- anti_collision --- */
int anti_collision(int fd)
{
    unsigned char buf_w[64] = {0}, buf_r[64] = {0};
    int ret;
    fd_set fd_r;
    struct timeval timeout;

    buf_w[0] = 0x08;
    buf_w[1] = 0x02;
    buf_w[2] = 'B';
    buf_w[3] = 0x02;
    buf_w[4] = 0x93;
    buf_w[5] = 0x00;
    buf_w[6] = calculate_bcc(buf_w, buf_w[0] - 2);
    buf_w[7] = 0x03;

    timeout.tv_sec = 300;
    timeout.tv_usec = 0;
    FD_ZERO(&fd_r);
    FD_SET(fd, &fd_r);
    write(fd, buf_w, 8);

    ret = select(fd + 1, &fd_r, NULL, NULL, &timeout);
    if (ret <= 0)
        return -1;
    ret = read(fd, buf_r, 10);
    if (ret < 0)
        return -1;
    if (buf_r[2] == 0x00)
    {
        memcpy(card_uid, &buf_r[4], 4);
        return 0;
    }
    return -1;
}

/* --- select_card --- */
int select_card(int fd)
{
    unsigned char buf_w[128], buf_r[128];
    int ret;
    fd_set fd_r;
    struct timeval timeout;

    memset(buf_w, 0, 128);
    memset(buf_r, 0, 128);
    buf_w[0] = 0x0B;
    buf_w[1] = 0x02;
    buf_w[2] = 'C';
    buf_w[3] = 0x05;
    buf_w[4] = 0x93;
    memcpy(&buf_w[5], card_uid, 4);
    buf_w[9] = calculate_bcc(buf_w, buf_w[0] - 2);
    buf_w[10] = 0x03;

    timeout.tv_sec = 300;
    timeout.tv_usec = 0;
    FD_ZERO(&fd_r);
    FD_SET(fd, &fd_r);

    write(fd, buf_w, buf_w[0]);
    ret = select(fd + 1, &fd_r, NULL, NULL, &timeout);
    if (ret <= 0)
        return -1;
    ret = read(fd, buf_r, 7);
    if (ret < 0)
        return -1;
    if (buf_r[2] == 0x00)
        return 0;
    return -1;
}

/* --- authenticate_key --- */
int authenticate_key(int fd, int block, unsigned char key_type)
{
    unsigned char buf_w[128], buf_r[128];
    int ret;
    fd_set fd_r;
    struct timeval timeout;

    memset(buf_w, 0, 128);
    memset(buf_r, 0, 128);
    buf_w[0] = 0x12;
    buf_w[1] = 0x02;
    buf_w[2] = 'F';
    buf_w[3] = 12;
    buf_w[4] = key_type;
    memcpy(&buf_w[5], card_uid, 4);
    memcpy(&buf_w[9], key_a_buffer, 6);
    buf_w[15] = block;
    buf_w[16] = calculate_bcc(buf_w, buf_w[0] - 2);
    buf_w[17] = 0x03;

    timeout.tv_sec = 300;
    timeout.tv_usec = 0;
    FD_ZERO(&fd_r);
    FD_SET(fd, &fd_r);

    write(fd, buf_w, buf_w[0]);
    ret = select(fd + 1, &fd_r, NULL, NULL, &timeout);
    if (ret <= 0)
        return -1;
    ret = read(fd, buf_r, 7);
    if (ret < 0)
        return -1;
    if (buf_r[2] == 0x00)
        return 0;
    return -1;
}

/* --- read_block --- */
int read_block(int fd, unsigned char block)
{
    unsigned char buf_w[128], buf_r[128];
    int ret;
    fd_set fd_r;
    struct timeval timeout;

    memset(buf_w, 0, 128);
    memset(buf_r, 0, 128);
    buf_w[0] = 0x07;
    buf_w[1] = 0x02;
    buf_w[2] = 'G';
    buf_w[3] = 0x01;
    buf_w[4] = block;
    buf_w[5] = calculate_bcc(buf_w, buf_w[0] - 2);
    buf_w[6] = 0x03;

    timeout.tv_sec = 300;
    timeout.tv_usec = 0;
    FD_ZERO(&fd_r);
    FD_SET(fd, &fd_r);

    write(fd, buf_w, buf_w[0]);
    ret = select(fd + 1, &fd_r, NULL, NULL, &timeout);
    if (ret <= 0)
        return -1;
    ret = read(fd, buf_r, 23);
    if (ret < 0)
        return -1;
    if (buf_r[2] == 0x00)
    {
        usleep(10 * 1000);
        read(fd, &buf_r[ret], 6);
        memcpy(read_data_buffer, &buf_r[4], 16);
        return 0;
    }
    return -1;
}

/* --- write_block --- */
int write_block(int fd, unsigned char block)
{
    unsigned char buf_w[128], buf_r[128];
    int ret;
    fd_set fd_r;
    struct timeval timeout;

    memset(buf_w, 0, 128);
    memset(buf_r, 0, 128);
    buf_w[0] = 23;
    buf_w[1] = 0x02;
    buf_w[2] = 'H';
    buf_w[3] = 0x11;
    buf_w[4] = block;
    memcpy(&buf_w[5], write_data_buffer, 16);
    buf_w[21] = calculate_bcc(buf_w, buf_w[0] - 2);
    buf_w[22] = 0x03;

    timeout.tv_sec = 300;
    timeout.tv_usec = 0;
    FD_ZERO(&fd_r);
    FD_SET(fd, &fd_r);

    write(fd, buf_w, 23);
    ret = select(fd + 1, &fd_r, NULL, NULL, &timeout);
    if (ret <= 0)
        return -1;
    ret = read(fd, buf_r, 7);
    if (ret < 0)
        return -1;
    if (buf_r[2] == 0x00)
        return 0;
    return -1;
}

/* ============= 以上全部从 RFID.c 原样复制 ============= */

/* ---------- 公开 API 包装层 ---------- */

int rfid_init(void)
{
    g_fd = open(SERIAL_DEVICE, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (g_fd < 0) {
        printf("RFID: open %s fail!\n", SERIAL_DEVICE);
        return -1;
    }
    serial_init(g_fd);
    printf("RFID: 串口 /dev/ttyS0 已初始化\n");
    return 0;
}

void rfid_deinit(void)
{
    if (g_fd >= 0) {
        close(g_fd);
        g_fd = -1;
    }
}

int rfid_read_card(uint32_t *card_number)
{
	time_t start;

	if (g_fd < 0)
		return -1;

	/*
	 * 完全模仿原始 RFID.c main() 的无卡等待策略：
	 * 没卡时 request_card 返回 1 → usleep(500ms) → 重试
	 * 有卡时才往下走防碰撞→选卡
	 * 最长等 30 秒，超时返回 -1
	 */
	start = time(NULL);
	while (time(NULL) - start < 30) {

		/* 寻卡：没卡返回1，有卡返回0 */
		if (request_card(g_fd)) {
			usleep(500000);   /* 与原始 RFID.c 一致 */
			continue;
		}
		usleep(30 * 1000);

		/* 防碰撞 */
		if (anti_collision(g_fd))
			continue;
		usleep(30 * 1000);

		/* 选卡 */
		if (select_card(g_fd))
			continue;

		/* 成功 → UID → 十进制卡号 */
		*card_number = ((uint32_t)card_uid[0] << 24) |
			       ((uint32_t)card_uid[1] << 16) |
			       ((uint32_t)card_uid[2] << 8)  |
			       ((uint32_t)card_uid[3]);
		return 0;
	}

	return -1;	/* 30 秒超时 */
}

int rfid_write_block(uint8_t block, const uint8_t *data)
{
    if (g_fd < 0)
        return -1;

    /* 把 data 拷进全局 write_data_buffer */
    memcpy(write_data_buffer, data, 16);

    if (authenticate_key(g_fd, block, KEY_A))
        return -1;
    usleep(300 * 1000);

    if (write_block(g_fd, block))
        return -1;

    return 0;
}

int rfid_read_block(uint8_t block, uint8_t *data)
{
    if (g_fd < 0)
        return -1;

    memset(read_data_buffer, 0, 16);

    if (authenticate_key(g_fd, block, KEY_A))
        return -1;
    usleep(300 * 1000);

    if (read_block(g_fd, block))
        return -1;

    /* 从全局 read_data_buffer 拷出 */
    memcpy(data, read_data_buffer, 16);
    return 0;
}

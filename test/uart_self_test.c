/*
 * uart_self_test.c — 串口编程手写练习
 *
 * 目的：从零手写 termios 配置 + 串口收发
 * 不复制粘贴，理解每个字段的含义
 *
 * 接线：把 /dev/ttyS0 的 TX 和 RX 用杜邦线短接
 * 效果：发什么就收什么（自发自收）
 *
 * 编译：aarch64-linux-gnu-gcc -o uart_test.out uart_self_test.c
 * 运行：./uart_test.out
 */

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <string.h>

#define DEVICE  "/dev/ttyS0"

/* ═══════════════════════════════════════════
 * 练习1：补全 termios 配置
 *
 * 目标：配置 115200-8N1 原始模式
 *
 * 参考口诀：
 *   cfmakeraw               → 原始模式
 *   输入波特率=输出波特率    → 一般设相同
 *   CLOCAL|CREAD            → 使能接收
 *   ~CSIZE|CS8              → 8 数据位
 *   ~PARENB                 → 无校验
 *   ~CSTOPB                 → 1 停止位
 *   VMIN=1, VTIME=10        → 至少1字节，最多等1秒
 * ═══════════════════════════════════════════ */
static int uart_init(int fd)
{
    struct termios tios;

    /* ① 先清零 */
    bzero(&tios, sizeof(tios));

    /* ② 原始模式（逐字节，不做行编辑） */
    cfmakeraw(&tios);

    /* ③ 波特率设为 115200 */
    cfsetispeed(&tios, B115200);
    cfsetospeed(&tios, B115200);

    /* ④ 使能接收 */
    tios.c_cflag |= CLOCAL | CREAD;

    /* ⑤ 8 数据位 */
    tios.c_cflag &= ~CSIZE;
    tios.c_cflag |= CS8;

    /* ⑥ 无校验 */
    tios.c_cflag &= ~PARENB;

    /* ⑦ 1 停止位 */
    tios.c_cflag &= ~CSTOPB;

    /* ⑧ 读取策略 */
    tios.c_cc[VMIN] = 1;
    tios.c_cc[VTIME] = 10;

    /* ⑨ 清缓冲区并生效 */
    tcflush(fd, TCIFLUSH);
    return tcsetattr(fd, TCSANOW, &tios);
}

/* ═══════════════════════════════════════════
 * 练习2：收发测试
 * 目标：write 发一段话，read 收回来
 * ═══════════════════════════════════════════ */
static void loopback_test(int fd)
{
    char tx[] = "Hello RK3568! UART test.\r\n";
    char rx[64] = {0};
    int n;

    /* ① 发送 */
    write(fd, tx, strlen(tx));
    printf("[发] %s", tx);

    /* ② 等 100ms 让数据传完 */
    usleep(100000);

    /* ③ 接收 */
    n = read(fd, rx, sizeof(rx) - 1);
    if (n > 0) {
        rx[n] = '\0';
        printf("[收] %s\n", rx);
        printf("  收发 %s\n",
               strlen(tx) == (size_t)n ? "✅ 一致" : "❌ 不一致，检查接线");
    } else {
        printf("⚠ 没收到数据\n");
    }
}

/* ═══════════════════════════════════════════
 * 练习3：交互式收发
 * 目标：输入一行，发出去，收回来
 * ═══════════════════════════════════════════ */
static void interactive_test(int fd)
{
    char input[128];
    char echo[128];
    int n;

    printf("\n--- 交互模式 ---\n");
    printf("输入 'quit' 退出\n");

    while (1) {
        printf("> ");
        fflush(stdout);

        if (!fgets(input, sizeof(input), stdin))
            break;
        input[strcspn(input, "\n")] = '\0';

        if (strcmp(input, "quit") == 0)
            break;

        /* 发 */
        write(fd, input, strlen(input));
        write(fd, "\r\n", 2);

        /* 等 50ms */
        usleep(50000);

        /* 收 */
        n = read(fd, echo, sizeof(echo) - 1);
        if (n > 0) {
            echo[n] = '\0';
            printf("  回显: %s\n", echo);
        }
    }
}

int main(void)
{
    int fd;

    /* 打开串口 */
    fd = open(DEVICE, O_RDWR | O_NOCTTY);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    /* 初始化串口 */
    if (uart_init(fd)) {
        printf("配置失败\n");
        close(fd);
        return 1;
    }
    printf("串口 %s 已打开 (115200-8N1)\n", DEVICE);
    printf("请把 TX 和 RX 用杜邦线短接，然后按回车\n");
    getchar();

    loopback_test(fd);
    interactive_test(fd);

    close(fd);
    printf("已关闭\n");
    return 0;
}

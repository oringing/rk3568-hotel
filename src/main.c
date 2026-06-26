/*
 * RFID 酒店房卡管理系统 — 主程序
 *
 * 功能：入住 / 续住 / 退房 / 信息查询 / RFID开门
 *
 * 开发板差异适配：
 *   - RK3568 终端退格键显示 ^H → 采用"全部输完统一确认"策略
 *   - 交叉编译 aarch64-linux-gnu-gcc
 *
 * 边界处理：
 *   - SIGINT 信号 → 清理 GPIO + 关闭数据库
 *   - 输入错误 → 返回值检查 + 缓冲区清空
 *   - RFID 读卡失败 → 重试3次
 *   - 数据库异常 → 报错但不崩溃
 *
 * 编译：make（使用 Makefile）
 * 运行：./hotel.out
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

#include "rfid.h"
#include "db.h"
#include "buzzer.h"
#include "led.h"

/* ---------- 信号处理 ---------- */

/*
 * sigint_handler - 处理 Ctrl+C 信号
 *
 * 如果不处理 SIGINT，用户在蜂鸣器响时按 Ctrl+C 退出，
 * GPIO 会保持高电平，蜂鸣器一直响到重启板子。
 *
 * 清理顺序：
 *   1. 关蜂鸣器（最紧急，防止噪音）
 *   2. 关所有LED
 *   3. 关闭数据库（防止数据损坏）
 *   4. 关闭RFID串口
 */
static void sigint_handler(int sig)
{
	(void)sig;	/* 未使用参数，避免编译警告 */

	printf("\n\n收到中断信号，正在清理资源...\n");

	buzz_off();		/* 关蜂鸣器 */
	led_all_off();		/* 关所有LED */
	rfid_deinit();		/* 关闭RFID串口 */
	db_close();		/* 关闭数据库 */

	printf("已安全退出。\n");
	exit(0);
}

/* ---------- 输入辅助函数 ---------- */

/*
 * get_int_input - 带错误保护的整数输入
 *
 * 读取一个整数，自动清空输入缓冲区。
 * 如果用户输入了非数字（如字母），返回 -1 供调用方判断。
 *
 * 返回值：成功=输入的整数, 失败=-1
 */
static int get_int_input(void)
{
	int val;
	int ret;
	int c;

	ret = scanf("%d", &val);

	/* 清空缓冲区直到行尾，防止残留字符影响下一次输入 */
	while ((c = getchar()) != '\n' && c != EOF)
		;

	if (ret != 1)
		return -1;	/* 非数字输入 */

	return val;
}

/*
 * get_str_input - 带缓冲区溢出防护的字符串输入
 * @buf:  目标缓冲区
 * @size: 缓冲区大小
 *
 * 使用 fgets 替代 scanf("%s")，不会溢出。
 * 自动去掉结尾的换行符。
 * 如果输入超长，清空剩余缓冲区。
 */
static void get_str_input(char *buf, int size)
{
	int c;

	if (!fgets(buf, size, stdin))
		return;		/* EOF */

	/* 去掉末尾换行符 */
	size_t len = strlen(buf);
	if (len > 0 && buf[len - 1] == '\n') {
		buf[len - 1] = '\0';
	} else {
		/* 输入超长，清空剩余缓冲区 */
		while ((c = getchar()) != '\n' && c != EOF)
			;
	}
}

/*
 * confirm_input - 显示确认对话框，等待用户选择
 * @info: 格式化的确认信息
 *
 * 返回：1=确认提交, 2=重新输入
 */
static int confirm_input(const char *info)
{
	int choice;

	printf("\n──────────────────────────────────────\n");
	printf("%s", info);
	printf("  1=确认提交  2=重新输入              \n");
	printf("──────────────────────────────────────\n");
	printf("请选择: ");

	choice = get_int_input();
	while (choice != 1 && choice != 2) {
		printf("输入无效，请选择 1 或 2: ");
		choice = get_int_input();
	}

	return choice;
}

/* ---------- 菜单 ---------- */

static void show_menu(void)
{
	printf("\n");
	printf("═══════════════════════════════════════\n");
	printf("    RFID 酒店房卡管理系统              \n");
	printf("───────────────────────────────────────\n");
	printf("  1. 入住 (Check-in)                  \n");
	printf("  2. 续住 (Extend)                    \n");
	printf("  3. 退房 (Check-out)                 \n");
	printf("  4. 显示所有入住信息                  \n");
	printf("  5. 开门 (Open Door)                 \n");
	printf("  6. 退出                             \n");
	printf("═══════════════════════════════════════\n");
	printf("请选择 (1-6): ");
}

/* ---------- 功能函数 ---------- */

/*
 * check_in - 入住
 *
 * 流程：
 *   刷卡 → 读取卡号 → 确认卡未登记
 *   → 输入姓名/房间号/天数
 *   → 统一确认 → 写入数据库 → 蜂鸣器提示
 *
 * 注意：输入过程中退格键不可用（RK3568终端特性），
 *       所有字段输完后统一确认，发现错误选"2=重新输入"
 */
static void check_in(void)
{
	uint32_t card_num;
	char name[32];
	int room;
	int days;
	char info[512];

	printf("\n========== 入住 ==========\n");

	/* 1. 刷卡 */
	printf("请将卡片放在读卡器上...\n");
	if (rfid_read_card(&card_num) != 0) {
		printf("❌ 读卡失败，请重试\n");
		buzz_dididi();
		return;
	}
	printf("卡号: %u\n", card_num);

	/* 2. 检查卡片是否正在入住中（status=1） */
	{
		int cur_status;
		if (db_card_lookup(card_num, NULL, NULL, &cur_status) == 0
		    && cur_status == 1) {
			printf("❌ 此卡当前正在入住中，请勿重复入住\n");
			buzz_dididi();
			return;
		}
	}

	/* 3. 显示可用房间列表 */
	db_show_rooms();

	/* 4. 循环输入 + 统一确认 */
	while (1) {
		printf("\n请输入入住信息:\n");

		/* 姓名 */
		printf("姓名: ");
		get_str_input(name, sizeof(name));
		if (strlen(name) == 0) {
			printf("姓名不能为空！\n");
			continue;
		}

		/* 房间号 */
		printf("\n请输入房间号: ");
		room = get_int_input();
		if (room <= 0 || !db_room_exists(room)) {
			printf("房间号不存在！请选择列表中的房间号\n");
			continue;
		}
		if (!db_room_available(room)) {
			printf("该房间已入住，请选择其他房间\n");
			continue;
		}

		/* 天数 */
		printf("入住天数: ");
		days = get_int_input();
		if (days <= 0 || days > 365) {
			printf("天数无效（1~365天）！\n");
			continue;
		}

		/* 4. 统一确认 */
		snprintf(info, sizeof(info),
			 "  入住信息确认:                    \n"
			 "  卡号: %-28u \n"
			 "  姓名: %-28s \n"
			 "  房间: %-4d 号 %20s\n"
			 "  天数: %-4d 天 %20s\n",
			 card_num, name, room, "", days, "");

		if (confirm_input(info) == 1) {
			/* 5. 执行入住 */
			if (db_checkin(card_num, name, room, days) == 0) {
				db_log("CHECKIN", card_num, room, "成功");
				printf("\n✅ 入住成功！\n");
				printf("   卡号: %u  姓名: %s  房间: %d\n",
				       card_num, name, room);
				buzz_di();	/* 嘀一声 */
			} else {
				printf("\n❌ 入住失败，请检查数据库\n");
				buzz_dididi();
			}
			break;
		}
		/* 选 2 → 重新输入，继续循环 */
		printf("\n请重新输入\n");
	}
}

/*
 * extend - 续住
 *
 * 输入房间号和续住天数，数据库更新到期日
 */
static void extend(void)
{
	int room;
	int days;
	char info[256];

	printf("\n========== 续住 ==========\n");

	while (1) {
		printf("房间号: ");
		room = get_int_input();
		if (room <= 0) {
			printf("房间号无效！\n");
			continue;
		}

		printf("续住天数: ");
		days = get_int_input();
		if (days <= 0 || days > 365) {
			printf("天数无效（1~365天）！\n");
			continue;
		}

		snprintf(info, sizeof(info),
			 "  续住信息确认:                    \n"
			 "  房间: %-4d 号 %20s\n"
			 "  续住: %-4d 天 %20s\n",
			 room, "", days, "");

		if (confirm_input(info) == 1) {
			if (db_extend(room, days) == 0) {
				db_log("EXTEND", 0, room, "成功");
				printf("\n✅ 续住成功！房间 %d 已延长 %d 天\n",
				       room, days);
				buzz_longdi();
			} else {
				printf("\n❌ 续住失败，请检查房间号\n");
				buzz_dididi();
			}
			break;
		}
		printf("\n请重新输入\n");
	}
}

/*
 * check_out - 退房
 *
 * 输入房间号，确认后退房
 */
static void check_out(void)
{
	int room;
	char info[256];

	printf("\n========== 退房 ==========\n");

	while (1) {
		printf("房间号: ");
		room = get_int_input();
		if (room <= 0) {
			printf("房间号无效！\n");
			continue;
		}

		snprintf(info, sizeof(info),
			 "  退房信息确认:                    \n"
			 "  房间 %-4d 号将退房 %14s\n",
			 room, "");

		if (confirm_input(info) == 1) {
			if (db_checkout(room) == 0) {
				db_log("CHECKOUT", 0, room, "成功");
				printf("\n✅ 退房成功！房间 %d 已空闲\n", room);
				buzz_di();
			} else {
				printf("\n❌ 退房失败，房间 %d 可能无入住记录\n",
				       room);
				buzz_dididi();
			}
			break;
		}
		printf("\n请重新输入\n");
	}
}

/*
 * show_all - 显示所有入住信息
 */
static void show_all(void)
{
	printf("\n========== 入住信息 ==========\n");
	db_show_all();
}

/*
 * open_door - 开门（刷卡验证）
 *
 * 流程：
 *   刷卡 → 读取卡号 → 数据库查询
 *   → 查到且入住中 → 欢迎
 *   → 未查到或已退房 → 拒绝
 */
static void open_door(void)
{
	uint32_t card_num;
	char name[32] = "";
	int room = 0;
	int status = 0;

	printf("\n========== 开门 ==========\n");
	printf("请刷卡验证...\n");

	if (rfid_read_card(&card_num) != 0) {
		printf("❌ 读卡失败，请重试\n");
		buzz_dididi();
		return;
	}
	printf("卡号: %u\n", card_num);

	/* 查询数据库 */
	if (db_card_lookup(card_num, name, &room, &status) == 0) {
		if (status == 1) {
			/* 入住中 → 开门成功 */
			printf("\n✅ 欢迎 %s，房间 %d\n", name, room);
			db_log("ACCESS", card_num, room, "通过");
			buzz_di();
		} else {
			/* 已退房 */
			printf("\n❌ 该卡已退房，无法开门\n");
			db_log("ACCESS", card_num, room, "拒绝-已退房");
			buzz_dididi();
		}
	} else {
		/* 未登记的卡 */
		printf("\n❌ 未知卡片，无法开门\n");
		db_log("ACCESS", card_num, 0, "拒绝-未知卡");
		buzz_dididi();
	}
}

/* ---------- 主函数 ---------- */

int main(void)
{
	int choice;

	/* 注册信号处理：必须在初始化前注册，防止中途退出 */
	signal(SIGINT, sigint_handler);

	/* 初始化各模块 */
	printf("RFID 酒店房卡管理系统 v1.0\n");
	printf("正在初始化...\n");

	if (rfid_init() != 0) {
		printf("⚠ RFID模块初始化失败，RFID功能不可用\n");
		/* 不退出，菜单仍然可以操作数据库 */
	}

	if (db_init() != 0) {
		printf("❌ 数据库初始化失败，程序无法运行\n");
		rfid_deinit();
		return 1;
	}

	/* 硬件反馈初始化（蜂鸣器和LED先init，最后加反馈调用） */
	buzz_init();
	led_init();
	led_ctrl(0, 1);		/* LED0 亮 = 系统运行中 */

	printf("初始化完成。请输入操作编号。\n");

	/* 主菜单循环 */
	while (1) {
		show_menu();
		choice = get_int_input();

		switch (choice) {
		case 1:
			check_in();
			break;
		case 2:
			extend();
			break;
		case 3:
			check_out();
			break;
		case 4:
			show_all();
			break;
		case 5:
			open_door();
			break;
		case 6:
			printf("\n感谢使用，正在退出...\n");
			buzz_off();
			led_all_off();
			rfid_deinit();
			db_close();
			printf("已安全退出。\n");
			return 0;
		default:
			printf("❌ 无效选择，请输入 1-6\n");
			break;
		}
	}
}

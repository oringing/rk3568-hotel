#ifndef __DB_H__
#define __DB_H__

/*
 * 数据库模块 - SQLite3 酒店管理系统持久层
 *
 * 负责所有数据的存储和查询：
 * - 卡片信息：卡号/房间/客人/有效期
 * - 房间信息：房型/价格/状态
 * - 操作日志：所有操作的审计追踪
 *
 * 数据库文件：attendance.db（自动创建在工作目录）
 * 表结构：cards / rooms / logs（详见 db.c）
 */

#include <stdint.h>

/*
 * db_init - 打开数据库并创建表
 * 如果表已存在（第二次运行），CREATE IF NOT EXISTS 避免报错
 * 返回：0=成功, -1=失败
 */
int db_init(void);

/*
 * db_close - 关闭数据库连接
 * 程序退出时务必调用，防止数据丢失
 */
void db_close(void);

/*
 * db_card_exists - 检查卡号是否已登记
 * @card_number: 十进制卡号
 * 返回：1=已存在, 0=不存在, -1=查询失败
 */
int db_card_exists(uint32_t card_number);

/*
 * db_card_lookup - 查询卡片信息
 * @card_number: 十进制卡号
 * @name:  [输出] 客人姓名缓冲区（≥32字节），可为NULL
 * @room:  [输出] 房间号，可为NULL
 * @status:[输出] 状态(1=入住中/0=已退房)，可为NULL
 *
 * 返回：0=找到, -1=未找到或失败
 */
int db_card_lookup(uint32_t card_number, char *name, int *room, int *status);

/*
 * db_checkin - 办理入住
 * @card_number: 十进制卡号
 * @name:  客人姓名
 * @room:  房间号
 * @days:  入住天数（用于计算到期日：date('now', '+days days')）
 *
 * 返回：0=成功, -1=失败（房间已入住/卡已登记/写入失败）
 */
int db_checkin(uint32_t card_number, const char *name, int room, int days);

/*
 * db_checkout - 办理退房
 * @room: 房间号
 *
 * 将 cards 中该房间 status 设为 0，rooms 中设为空闲
 * 返回：0=成功, -1=失败（房间无入住记录）
 */
int db_checkout(int room);

/*
 * db_extend - 续住（延长有效期）
 * @room: 房间号
 * @days: 续住天数
 *
 * 在 expire_date 基础上增加天数
 * 返回：0=成功, -1=失败
 */
int db_extend(int room, int days);

/*
 * db_show_all - 显示所有入住中的信息
 *
 * 打印格式：
 *   卡号          | 姓名   | 房间 | 到期日     | 入住日期
 *   2712849364    | 张三   | 101  | 2026-06-28 | 2026-06-25
 *
 * 底部统计当前入住总人数
 */
void db_show_all(void);

/*
 * db_show_rooms - 显示所有房间信息（房号/类型/价格/是否空闲）
 */
void db_show_rooms(void);

/*
 * db_room_exists - 检查房间号是否存在
 * 返回：1=存在, 0=不存在
 */
int db_room_exists(int room);

/*
 * db_room_available - 检查房间是否空闲（status=0）
 * 返回：1=空闲, 0=已入住或不存在
 */
int db_room_available(int room);

/*
 * db_log - 记录操作日志
 * @event_type: 事件类型（CHECKIN/CHECKOUT/EXTEND/ACCESS）
 * @card_number: 十进制卡号（0=无卡操作）
 * @room: 房间号（0=无房间操作）
 * @result: 操作结果描述
 *
 * 返回：0=成功, -1=失败
 */
int db_log(const char *event_type, uint32_t card_number,
	   int room, const char *result);

#endif /* __DB_H__ */

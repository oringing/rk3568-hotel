/*
 * 数据库模块实现 - SQLite3
 *
 * 数据库文件：attendance.db（sqlite3_open 自动创建）
 *
 * 表设计（基于 sqlite3数据库.md 的 hotel 方案）：
 *
 * cards 表 - 卡片入住记录
 *   card_number: 十进制卡号（UID转换而来），UNIQUE
 *   room_number: 绑定的房间号
 *   expire_date: 到期日期（SQLite TEXT，格式 YYYY-MM-DD）
 *   status:      1=入住中, 0=已退房
 *   guest_name:  客人姓名
 *   checkin_date: 入住日期，自动填入 date('now')
 *
 * rooms 表 - 房间信息（预置数据）
 *   room_number: 房间号（主键）
 *   room_type:   房型（标准间/大床房/套房）
 *   price:       价格
 *   status:      0=空闲, 1=已入住
 *
 * logs 表 - 操作审计日志
 *   event_type:  CHECKIN/CHECKOUT/EXTEND/ACCESS
 *   card_number: 十进制卡号
 *   room_number: 房间号
 *   result:      操作结果
 *   timestamp:   自动记录当前时间
 *
 * 编译需链接：-lsqlite3
 * 交叉编译：aarch64-linux-gnu-gcc -lsqlite3
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>

#include "db.h"

/* ---------- 静态全局 ---------- */

static sqlite3 *db = NULL;	/* 数据库连接句柄，NULL=未打开 */

/* ---------- 内部辅助 ---------- */

/*
 * db_exec - 执行无返回结果的 SQL（INSERT/UPDATE/DELETE/CREATE）
 * @sql: SQL 语句
 * 返回：SQLITE_OK(0)=成功, 其他=失败
 *
 * 封装 sqlite3_exec，自动处理错误信息打印
 */
static int db_exec(const char *sql)
{
	char *errmsg = NULL;
	int rc;

	rc = sqlite3_exec(db, sql, 0, 0, &errmsg);
	if (rc != SQLITE_OK) {
		printf("DB: SQL 执行失败 [%s]\n  → %s\n", sql, errmsg);
		sqlite3_free(errmsg);
	}

	return rc;
}

/* ---------- SQL 建表语句 ---------- */

static const char *SQL_CREATE_CARDS =
	"CREATE TABLE IF NOT EXISTS cards ("
	"id          INTEGER PRIMARY KEY AUTOINCREMENT,"
	"card_number INTEGER UNIQUE NOT NULL,"
	"room_number INTEGER NOT NULL,"
	"expire_date TEXT NOT NULL,"
	"status      INTEGER DEFAULT 1,"
	"guest_name  TEXT,"
	"checkin_date TEXT DEFAULT (date('now'))"
	");";

static const char *SQL_CREATE_ROOMS =
	"CREATE TABLE IF NOT EXISTS rooms ("
	"room_number INTEGER PRIMARY KEY,"
	"room_type   TEXT DEFAULT '标准间',"
	"price       REAL DEFAULT 200.0,"
	"status      INTEGER DEFAULT 0"
	");";

static const char *SQL_CREATE_LOGS =
	"CREATE TABLE IF NOT EXISTS logs ("
	"id          INTEGER PRIMARY KEY AUTOINCREMENT,"
	"event_type  TEXT,"
	"card_number INTEGER,"
	"room_number INTEGER,"
	"result      TEXT,"
	"timestamp   DATETIME DEFAULT (datetime('now', 'localtime'))"
	");";

/* ---------- 公开 API ---------- */

/*
 * db_init - 初始化数据库
 *
 * 1. 打开（或创建）attendance.db
 * 2. 创建三张表（IF NOT EXISTS）
 *
 * 返回：0=成功, -1=失败
 */
int db_init(void)
{
	int rc;

	rc = sqlite3_open("attendance.db", &db);
	if (rc != SQLITE_OK) {
		printf("DB: 打开数据库失败: %s\n", sqlite3_errmsg(db));
		sqlite3_close(db);
		db = NULL;
		return -1;
	}

	printf("DB: 数据库已打开 (attendance.db)\n");

	/* 创建三张表 */
	if (db_exec(SQL_CREATE_CARDS) != SQLITE_OK ||
	    db_exec(SQL_CREATE_ROOMS) != SQLITE_OK ||
	    db_exec(SQL_CREATE_LOGS) != SQLITE_OK) {
		printf("DB: 建表失败\n");
		sqlite3_close(db);
		db = NULL;
		return -1;
	}

	return 0;
}

/*
 * db_close - 关闭数据库
 */
void db_close(void)
{
	if (db) {
		sqlite3_close(db);
		db = NULL;
		printf("DB: 数据库已关闭\n");
	}
}

/*
 * db_card_exists - 检查卡号是否已登记（含已退房的记录）
 *
 * 使用预编译语句防止 SQL 注入（虽然卡号来自RFID非用户输入，但养成习惯）
 * 返回：1=已存在, 0=不存在, -1=失败
 */
int db_card_exists(uint32_t card_number)
{
	sqlite3_stmt *stmt;
	int rc;
	int exists = 0;

	const char *sql = "SELECT COUNT(*) FROM cards WHERE card_number = ?;";

	rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
	if (rc != SQLITE_OK) {
		printf("DB: 预编译失败: %s\n", sqlite3_errmsg(db));
		return -1;
	}

	sqlite3_bind_int64(stmt, 1, (sqlite3_int64)card_number);

	if (sqlite3_step(stmt) == SQLITE_ROW)
		exists = (sqlite3_column_int(stmt, 0) > 0) ? 1 : 0;

	sqlite3_finalize(stmt);
	return exists;
}

/*
 * db_card_lookup - 查询卡片信息
 *
 * 查找包含退房记录的所有卡片，但优先显示入住中的
 * 返回：0=找到, -1=未找到
 */
int db_card_lookup(uint32_t card_number, char *name, int *room, int *status)
{
	sqlite3_stmt *stmt;
	int rc;
	int found = -1;

	/* 先查入住中的，再查全部 */
	const char *sql = "SELECT guest_name, room_number, status "
			  "FROM cards WHERE card_number = ? "
			  "ORDER BY status DESC, id DESC LIMIT 1;";

	rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
	if (rc != SQLITE_OK)
		return -1;

	sqlite3_bind_int64(stmt, 1, (sqlite3_int64)card_number);

	if (sqlite3_step(stmt) == SQLITE_ROW) {
		if (name) {
			const char *n = (const char *)sqlite3_column_text(stmt, 0);
			if (n)
				strncpy(name, n, 32);
			else
				name[0] = '\0';
		}
		if (room)
			*room = sqlite3_column_int(stmt, 1);
		if (status)
			*status = sqlite3_column_int(stmt, 2);
		found = 0;
	}

	sqlite3_finalize(stmt);
	return found;
}

/*
 * db_checkin - 入住
 *
 * 使用 SQLite 的 date('now', '+X days') 计算到期日
 * 相比在 C 代码中手动计算，更简洁且时区由 SQLite 管理
 *
 * 返回：0=成功, -1=失败
 */
int db_checkin(uint32_t card_number, const char *name, int room, int days)
{
	sqlite3_stmt *stmt;
	int rc;
	int updated = 0;

	/*
	 * 先尝试 UPDATE：卡已退房(status=0) → 重新入住
	 * 更新房间号、到期日、客人姓名，状态改回1
	 */
	const char *sql_update =
		"UPDATE cards SET room_number=?, "
		"expire_date=date('now', '+' || ? || ' days'), "
		"status=1, guest_name=?, "
		"checkin_date=date('now') "
		"WHERE card_number=? AND status=0;";

	rc = sqlite3_prepare_v2(db, sql_update, -1, &stmt, NULL);
	if (rc == SQLITE_OK) {
		sqlite3_bind_int(stmt, 1, room);
		sqlite3_bind_int(stmt, 2, days);
		sqlite3_bind_text(stmt, 3, name, -1, SQLITE_STATIC);
		sqlite3_bind_int64(stmt, 4, (sqlite3_int64)card_number);

		sqlite3_step(stmt);
		updated = sqlite3_changes(db);
		sqlite3_finalize(stmt);
	}

	/* UPDATE 没影响任何行 → 卡不存在，执行 INSERT */
	if (updated == 0) {
		const char *sql_insert =
			"INSERT INTO cards "
			"(card_number, room_number, expire_date, status, guest_name) "
			"VALUES (?, ?, date('now', '+' || ? || ' days'), 1, ?);";

		rc = sqlite3_prepare_v2(db, sql_insert, -1, &stmt, NULL);
		if (rc != SQLITE_OK) {
			printf("DB: 入住写入失败: %s\n", sqlite3_errmsg(db));
			return -1;
		}

		sqlite3_bind_int64(stmt, 1, (sqlite3_int64)card_number);
		sqlite3_bind_int(stmt, 2, room);
		sqlite3_bind_int(stmt, 3, days);
		sqlite3_bind_text(stmt, 4, name, -1, SQLITE_STATIC);

		rc = sqlite3_step(stmt);
		sqlite3_finalize(stmt);

		if (rc != SQLITE_DONE) {
			printf("DB: 入住写入失败: %s\n", sqlite3_errmsg(db));
			return -1;
		}
	}

	/* 更新房间状态为已入住 */
	char sql_room[128];
	snprintf(sql_room, sizeof(sql_room),
		 "UPDATE rooms SET status = 1 WHERE room_number = %d;", room);
	db_exec(sql_room);

	return 0;
}

/*
 * db_checkout - 退房
 *
 * 将 cards 表中该房间入住中的记录设为已退房
 * 将 rooms 表中该房间设为空闲
 *
 * 返回：0=成功, -1=失败（无入住记录）
 */
int db_checkout(int room)
{
	char sql[256];
	int changes;

	/* 更新卡片状态 */
	snprintf(sql, sizeof(sql),
		 "UPDATE cards SET status = 0 WHERE room_number = %d AND status = 1;",
		 room);
	db_exec(sql);

	/* 检查是否有记录被更新 */
	snprintf(sql, sizeof(sql),
		 "SELECT changes();");
	{
		sqlite3_stmt *stmt;

		if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
			if (sqlite3_step(stmt) == SQLITE_ROW)
				changes = sqlite3_column_int(stmt, 0);
			else
				changes = 0;
			sqlite3_finalize(stmt);
		} else {
			changes = 0;
		}
	}

	if (changes == 0) {
		printf("DB: 房间 %d 无入住记录\n", room);
		return -1;
	}

	/* 更新房间状态为空闲 */
	snprintf(sql, sizeof(sql),
		 "UPDATE rooms SET status = 0 WHERE room_number = %d;", room);
	db_exec(sql);

	return 0;
}

/*
 * db_extend - 续住
 *
 * 基于现有 expire_date 增加天数，使用 SQLite 的 date 函数
 * 返回：0=成功, -1=失败
 */
int db_extend(int room, int days)
{
	sqlite3_stmt *stmt;
	int rc;

	const char *sql = "UPDATE cards SET expire_date = "
			  "date(expire_date, '+' || ? || ' days') "
			  "WHERE room_number = ? AND status = 1;";

	rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
	if (rc != SQLITE_OK) {
		printf("DB: 预编译失败: %s\n", sqlite3_errmsg(db));
		return -1;
	}

	sqlite3_bind_int(stmt, 1, days);
	sqlite3_bind_int(stmt, 2, room);

	rc = sqlite3_step(stmt);
	sqlite3_finalize(stmt);

	if (rc != SQLITE_DONE || sqlite3_changes(db) == 0) {
		printf("DB: 续住失败，房间 %d 可能无入住记录\n", room);
		return -1;
	}

	return 0;
}

/* ---------- 公开 API ---------- */

void db_show_all(void)
{
	const char *sql = "SELECT card_number, guest_name, room_number, "
			  "expire_date, checkin_date "
			  "FROM cards WHERE status = 1 "
			  "ORDER BY room_number;";

	char *errmsg = NULL;
	int rc;

	/* 先查总数 */
	sqlite3_stmt *stmt;
	int count = 0;

	const char *count_sql = "SELECT COUNT(*) FROM cards WHERE status = 1;";
	if (sqlite3_prepare_v2(db, count_sql, -1, &stmt, NULL) == SQLITE_OK) {
		if (sqlite3_step(stmt) == SQLITE_ROW)
			count = sqlite3_column_int(stmt, 0);
		sqlite3_finalize(stmt);
	}

	if (count == 0) {
		printf("\n当前无入住记录\n");
		return;
	}

	/* 使用带回调的 exec 查询 */
	/* 注意：这里有一个小技巧 - 用 static 变量 print_row 里的 header_printed
	 * 每次调用 db_show_all 时重置它。这里用 exec 传参方式处理 */
	{
		//static int header_flag = 0;
		
		/* 实际上更简单：直接用预编译语句循环打印 */
		sqlite3_stmt *qstmt;

		if (sqlite3_prepare_v2(db, sql, -1, &qstmt, NULL) != SQLITE_OK) {
			printf("DB: 查询失败\n");
			return;
		}

		printf("\n===== 当前入住信息 (共 %d 条) =====\n", count);
		printf("%-15s | %-8s | %-4s | %-12s | %-12s\n",
		       "卡号", "姓名", "房间", "到期日", "入住日期");
		printf("-----------------+----------+------+--------------+--------------\n");

		while (sqlite3_step(qstmt) == SQLITE_ROW) {
			printf("%-15lld | %-8s | %-4d | %-12s | %-12s\n",
			       sqlite3_column_int64(qstmt, 0),
			       sqlite3_column_text(qstmt, 1) ?
				   (const char *)sqlite3_column_text(qstmt, 1) : "-",
			       sqlite3_column_int(qstmt, 2),
			       sqlite3_column_text(qstmt, 3) ?
				   (const char *)sqlite3_column_text(qstmt, 3) : "-",
			       sqlite3_column_text(qstmt, 4) ?
				   (const char *)sqlite3_column_text(qstmt, 4) : "-");
		}

		sqlite3_finalize(qstmt);
		printf("=============================\n\n");
	}

	(void)errmsg;
	(void)rc;
}

/*
 * db_show_rooms - 显示所有房间信息（房号/类型/价格/状态）
 *
 * 打印示例：
 *   房间号  | 类型     | 价格   | 状态
 *   101     | 标准间   | 200   | 空闲
 *   201     | 大床房   | 280   | 已入住
 */
void db_show_rooms(void)
{
	sqlite3_stmt *stmt;
	int rc;

	const char *sql = "SELECT room_number, room_type, price, status "
			  "FROM rooms ORDER BY room_number;";

	rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
	if (rc != SQLITE_OK) {
		printf("DB: 查询房间失败\n");
		return;
	}

	printf("\n可用的房间:\n");
	printf("%-6s | %-8s | %-6s | %s\n",
	       "房间号", "类型", "价格", "状态");
	printf("--------+----------+--------+--------\n");

	while (sqlite3_step(stmt) == SQLITE_ROW) {
		int num = sqlite3_column_int(stmt, 0);
		const char *type = (const char *)sqlite3_column_text(stmt, 1);
		double price = sqlite3_column_double(stmt, 2);
		int status = sqlite3_column_int(stmt, 3);

		printf("%-6d | %-8s | %-6.0f | %s\n",
		       num, type ? type : "-", price,
		       status ? "已入住" : "空闲");
	}

	sqlite3_finalize(stmt);
}

/*
 * db_room_exists - 检查房间号是否存在
 * @room: 房间号
 * 返回：1=存在, 0=不存在
 */
int db_room_exists(int room)
{
	sqlite3_stmt *stmt;
	int rc;
	int exists = 0;

	const char *sql = "SELECT COUNT(*) FROM rooms WHERE room_number = ?;";

	rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
	if (rc != SQLITE_OK)
		return 0;

	sqlite3_bind_int(stmt, 1, room);
	if (sqlite3_step(stmt) == SQLITE_ROW)
		exists = (sqlite3_column_int(stmt, 0) > 0) ? 1 : 0;

	sqlite3_finalize(stmt);
	return exists;
}

/*
 * db_room_available - 检查房间是否空闲
 * @room: 房间号
 * 返回：1=空闲, 0=已入住或不存在
 */
int db_room_available(int room)
{
	sqlite3_stmt *stmt;
	int rc;
	int avail = 0;

	const char *sql = "SELECT status FROM rooms WHERE room_number = ?;";

	rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
	if (rc != SQLITE_OK)
		return 0;

	sqlite3_bind_int(stmt, 1, room);
	if (sqlite3_step(stmt) == SQLITE_ROW)
		avail = (sqlite3_column_int(stmt, 0) == 0) ? 1 : 0;

	sqlite3_finalize(stmt);
	return avail;
}

/*
 * db_log - 记录操作日志
 *
 * 所有重要操作都记录日志，方便审计和排查
 * 返回：0=成功, -1=失败
 */
int db_log(const char *event_type, uint32_t card_number,
	   int room, const char *result)
{
	sqlite3_stmt *stmt;
	int rc;

	const char *sql = "INSERT INTO logs "
			  "(event_type, card_number, room_number, result) "
			  "VALUES (?, ?, ?, ?);";

	rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
	if (rc != SQLITE_OK)
		return -1;

	sqlite3_bind_text(stmt, 1, event_type, -1, SQLITE_STATIC);
	sqlite3_bind_int64(stmt, 2, (sqlite3_int64)card_number);
	sqlite3_bind_int(stmt, 3, room);
	sqlite3_bind_text(stmt, 4, result, -1, SQLITE_STATIC);

	rc = sqlite3_step(stmt);
	sqlite3_finalize(stmt);

	return (rc == SQLITE_DONE) ? 0 : -1;
}

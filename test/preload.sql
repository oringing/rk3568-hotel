-- preload.sql — 预置测试数据
--
-- 使用方式：
--   在开发板上执行： sqlite3 attendance.db < preload.sql
--   或在 sqlite3 交互环境中： .read preload.sql

-- 建表（与 db.c 中 db_init 一致）
CREATE TABLE IF NOT EXISTS cards (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    card_number INTEGER UNIQUE NOT NULL,
    room_number INTEGER NOT NULL,
    expire_date TEXT NOT NULL,
    status      INTEGER DEFAULT 1,
    guest_name  TEXT,
    checkin_date TEXT DEFAULT (date('now'))
);

CREATE TABLE IF NOT EXISTS rooms (
    room_number INTEGER PRIMARY KEY,
    room_type   TEXT DEFAULT '标准间',
    price       REAL DEFAULT 200.0,
    status      INTEGER DEFAULT 0
);

CREATE TABLE IF NOT EXISTS logs (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    event_type  TEXT,
    card_number INTEGER,
    room_number INTEGER,
    result      TEXT,
    timestamp   DATETIME DEFAULT (datetime('now', 'localtime'))
);

-- 预置房间（10间，含单人/双人/大床/套房，价格/天）
INSERT INTO rooms (room_number, room_type, price, status) VALUES
-- 单人间（3间）
(101, '单人间', 150.0, 0),
(102, '单人间', 150.0, 0),
(103, '单人间', 150.0, 0),
-- 标准间/双人房（3间）
(201, '标准间', 200.0, 0),
(202, '标准间', 200.0, 0),
(203, '标准间', 200.0, 0),
-- 大床房（2间）
(301, '大床房', 280.0, 0),
(302, '大床房', 280.0, 0),
-- 套房（2间）
(401, '套房',   420.0, 0),
(402, '套房',   420.0, 0);

-- 预置测试卡片
-- ⚠ IMPORTANT: 把下面的卡号改成你实际RFID卡的十进制卡号！
-- 获取方式：运行 hotel.out → 选5"开门" → 刷卡 → 看终端打印的卡号
INSERT INTO cards (card_number, room_number, expire_date, status, guest_name)
VALUES (2712849364, 0, '2026-12-31', 0, '测试卡A');

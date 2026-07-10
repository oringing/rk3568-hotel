# RFID 酒店房卡管理系统

> **ARM64 嵌入式 Linux 应用** | RK3568 · MFRC522 · SQLite3 · POSIX UART  
> 分层架构 · 交叉编译部署 · SQL 参数化查询 · 非阻塞 I/O

---

## 系统架构

```mermaid
block-beta
    columns 1
    
    block:app["应用层 Application Layer"]
        columns 5
        checkin["入住登记"]
        extend["续住管理"]
        checkout["退房处理"]
        door["刷卡开门"]
        audit["操作审计"]
    end
    
    space
    
    block:mid["中间件层 Middleware"]
        columns 4
        rfid["RFID 协议栈
        MFRC522 · BCC校验"]
        db["数据持久化
        SQLite3 · 预编译语句"]
        buzzer["蜂鸣器控制
        GPIO · sysfs"]
        led["LED 指示
        GPIO · sysfs"]
    end
    
    space
    
    block:os["系统调用接口 POSIX / Linux Syscalls"]
        columns 4
        uart["open / read / write
        select · termios"]
        sqlite["sqlite3 API
        prepare · bind · step"]
        gpio["sysfs GPIO
        export · value"]
        signal["sigaction
        SIGINT 捕获"]
    end
    
    space
    
    block:hw["硬件平台 Hardware — RK3568 ARM Cortex-A55"]
        columns 5
        uart0["UART0
        /dev/ttyS0"]
        mfrc["MFRC522
        SPI→UART"]
        gpio111["GPIO111"]
        gpio120["GPIO120-124"]
        nfc["NFC 卡片
        Mifare Classic"]
    end
    
    app --> mid
    mid --> os
    os --> hw
```

### 关键交互流程

```mermaid
sequenceDiagram
    participant User as 用户
    participant Menu as main.c 菜单
    participant RFID as rfid.c 协议栈
    participant DB as db.c SQLite3
    participant HW as GPIO 外设

    User->>Menu: 选择"入住"
    Menu->>RFID: rfid_read_card()
    RFID->>RFID: select() 轮询寻卡
    RFID-->>Menu: 卡号 (uint32_t)
    Note over Menu: 显示空闲房间列表
    User->>Menu: 输入姓名/房间/天数
    Menu->>DB: db_checkin(card, name, room, days)
    DB->>DB: 参数化 INSERT/UPDATE
    DB-->>Menu: 成功
    Menu->>HW: buzz_di() + 蜂鸣器短鸣
    Menu->>HW: LED1 亮 (刷卡成功指示)
    
    User->>Menu: 选择"开门"
    Menu->>RFID: rfid_read_card()
    RFID-->>Menu: 卡号
    Menu->>DB: db_card_lookup(card)
    DB-->>Menu: 姓名/房间/入住状态
    alt 入住中
        Menu->>HW: buzz_di() 欢迎提示
        Menu->>DB: db_log("ACCESS", ..., "通过")
    else 已退房/未知卡
        Menu->>HW: buzz_dididi() 拒绝提示
    end
```

---

## 技术栈

| 层级 | 关键技术 | 说明 |
|------|----------|------|
| **串口通信** | POSIX termios · select 多路复用 | `cfmakeraw()` 原始模式，9600-8N1；`VMIN`/`VTIME` 控制读取超时行为；非阻塞 I/O 避免死等 |
| **RFID 协议** | MFRC522 五步协议栈 | 寻卡→防碰撞→选卡→认证→读写；BCC 异或校验帧完整性；UID 大端拼接为十进制卡号 |
| **数据持久化** | SQLite3 C API · 预编译语句 | `sqlite3_prepare_v2` + `sqlite3_bind_*` 参数化查询；三表架构（cards/rooms/logs）|
| **硬件控制** | Linux sysfs GPIO 管理 | `export` → `direction=out` → `value` 三步操作；`fsync` 保证电平立即生效 |
| **构建系统** | GNU Make · aarch64-linux-gcc | `ARCH` 变量切换 arm64/x86 双模式；`$(wildcard)` 自动发现源文件 |
| **信号处理** | SIGINT 捕获与资源释放 | 按优先级顺序关闭：蜂鸣器→LED→数据库→串口，解决 GPIO 电平残留 |

---

## 功能概览

| 功能 | 触发方式 | 硬件反馈 | 数据操作 |
|------|----------|----------|----------|
| 入住登记 | 刷卡 + 输入信息 + 确认 | 蜂鸣器短鸣，LED1 亮 | INSERT/UPDATE cards，INSERT logs |
| 刷卡开门 | 刷卡自动识别 | 通过短鸣/拒绝三短鸣 | SELECT cards，INSERT logs |
| 续住管理 | 输入房间号 + 天数 | 蜂鸣器长鸣 | UPDATE cards.expire_date |
| 退房处理 | 输入房间号 + 确认 | 蜂鸣器短鸣 | UPDATE cards.status=0 |
| 信息查询 | 菜单选择 | — | SELECT cards JOIN rooms |
| 操作审计 | 自动记录 | — | INSERT logs（事件/卡号/房间/结果/时间戳） |

---

## 项目结构

```
project/
├── src/                    # 源文件（按功能模块分层）
│   ├── main.c              #   应用层：菜单循环 + 业务流程编排
│   ├── rfid.c              #   通信层：MFRC522 串口协议实现
│   ├── db.c                #   数据层：SQLite3 CRUD 封装
│   ├── buzzer.c            #   硬件层：蜂鸣器 GPIO 控制
│   └── led.c               #   硬件层：LED GPIO 控制
├── inc/                    # 头文件
│   ├── rfid.h · db.h · buzzer.h · led.h
├── test/                   # 测试与预置数据
│   ├── preload.sql         #   预置 10 间房（4 种房型）
│   ├── uart_self_test.c    #   串口编程手写练习（环回测试）
│   └── led_ioctl.c         #   GPIO ioctl 替代方案验证
├── docs/                   # 文档
├── build/                  # 编译产物（.o / .out），与源码隔离
├── Makefile                # 交叉编译构建脚本
└── .clang-format           # Linux 内核代码风格
```

---

## 快速开始

### 交叉编译

```bash
# 前置：配置 aarch64 工具链路径
export PATH=/usr/local/arm/aarch64-rk3568-linux-gnu-20231028/bin:$PATH

# ARM64 目标板
make ARCH=arm64          # 输出 build/hotel_arm.out (-O2 优化)

# x86_64 本地（仅语法验证）
make                     # 输出 build/hotel.out (-g -O0 调试)

# 清理
make clean
```

### 部署到 RK3568

```bash
# 1. 上传文件至开发板
sz build/hotel_arm.out test/preload.sql

# 2. 在开发板上初始化
sqlite3 attendance.db < preload.sql
chmod +x hotel_arm.out

# 3. 运行
./hotel_arm.out
```

---

## 数据库设计

### ER 模型

```mermaid
erDiagram
    CARDS ||--o{ LOGS : "产生"
    ROOMS ||--o{ LOGS : "关联"
    
    CARDS {
        int id PK
        int card_number UK "十进制卡号"
        int room_number FK "绑定房间"
        text expire_date "到期日期"
        int status "1=入住中 0=已退房"
        text guest_name "客人姓名"
        text checkin_date "入住日期"
    }
    
    ROOMS {
        int room_number PK "房间号"
        text room_type "单人/标准/大床/套房"
        real price "价格(元/天)"
        int status "0=空闲 1=已入住"
    }
    
    LOGS {
        int id PK
        text event_type "CHECKIN/CHECKOUT/EXTEND/ACCESS"
        int card_number "卡号"
        int room_number "房间号"
        text result "操作结果"
        datetime timestamp "本地时间"
    }
```

### 设计要点

- **卡片复用**：退房后不删除记录，再次入住时 UPDATE 复用，避免主键 ID 增长和表碎片
- **参数化查询**：全部使用 `sqlite3_prepare_v2` + `sqlite3_bind_*`，防止 SQL 注入
- **幂等初始化**：`CREATE TABLE IF NOT EXISTS`，重复运行不报错
- **时间戳**：logs 表使用 `datetime('now','localtime')` 记录本地时间

---

## 硬件接线

| GPIO | 外设 | 功能 |
|------|------|------|
| UART0 (`/dev/ttyS0`) | MFRC522 RFID 模块 | 寻卡 / 读写 |
| GPIO111 | 有源蜂鸣器 | 操作反馈（成功短鸣/失败三短鸣/重要长鸣） |
| GPIO120 | LED0 | 系统运行指示（常亮） |
| GPIO121 | LED1 | 刷卡成功指示 |
| GPIO123 | LED2 | 刷卡失败指示 |
| GPIO124 | LED3 | 预留 |

---

## 构建系统

```makefile
# 架构切换
ARCH ?= x86_64

ifeq ($(ARCH), arm64)
    CC      = aarch64-linux-gcc
    CFLAGS  = -Wall -Wextra -O2
else
    CC      = gcc
    CFLAGS  = -Wall -Wextra -g -O0
endif

# 自动发现源文件
SRCS = $(wildcard src/*.c)
OBJS = $(SRCS:src/%.c=build/%.o)
```

- 添加新 `.c` 文件无需修改 Makefile，`$(wildcard)` 自动发现
- arm64 开启 `-O2` 优化，x86 保留 `-g -O0` 调试符号
- `build/` 目录与 `src/` 隔离，`make clean` 仅删除编译产物

---

## 信号安全

程序通过 `signal(SIGINT, sigint_handler)` 捕获 Ctrl+C，在退出前按优先级释放资源：

```
1. buzz_off()      → 关闭蜂鸣器（最高优先级，防止长鸣）
2. led_all_off()   → 关闭所有 LED
3. rfid_deinit()   → 关闭串口文件描述符
4. db_close()      → 关闭数据库连接
```

> 不捕获 SIGINT 时，在蜂鸣器鸣响期间按 Ctrl+C 会导致 GPIO 保持高电平，蜂鸣器持续鸣响直到硬件重启。

---

## 代码风格

```bash
# 基于 .clang-format（Linux 内核风格）
clang-format -i src/*.c inc/*.h

# 预览差异
clang-format --dry-run --Werror src/*.c
```

| 规则 | 取值 |
|------|------|
| 缩进 | Tab, 宽度 8（Linux 内核风格） |
| 括号 | K&R（函数左括号不换行） |
| 指针 | `int *p`（左对齐） |
| 行宽 | 100 字符 |
| Include 排序 | 自动分组排序 |

---



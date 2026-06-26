# Makefile - RFID 酒店房卡管理系统
#
# 交叉编译（RK3568）：
#   export PATH=/usr/local/arm/aarch64-rk3568-linux-gnu-20231028/bin:$$PATH
#   make ARCH=arm64
#
# 本地编译（WSL 检查语法）：
#   make
#
# 清理：
#   make clean

ARCH ?= x86_64

# 目录结构
SRC_DIR = src
INC_DIR = inc
BUILD_DIR = build

# 源文件（自动查找 src/ 下的所有 .c）
SRCS = $(wildcard $(SRC_DIR)/*.c)
OBJS = $(SRCS:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)

# 架构配置
ifeq ($(ARCH), arm64)
    CROSS_COMPILE = aarch64-linux-
    CC = $(CROSS_COMPILE)gcc
    CFLAGS = -Wall -Wextra -O2 -I$(INC_DIR)
    LDFLAGS = -lsqlite3
    TARGET = $(BUILD_DIR)/hotel_arm.out
else
    CC = gcc
    CFLAGS = -Wall -Wextra -g -O0 -I$(INC_DIR)
    LDFLAGS = -lsqlite3
    TARGET = $(BUILD_DIR)/hotel.out
endif

.PHONY: all clean

all: $(TARGET)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -c -o $@ $<

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
	@echo "✅ 编译完成: $@"

clean:
	rm -rf $(BUILD_DIR)
	@echo "🧹 已清理"

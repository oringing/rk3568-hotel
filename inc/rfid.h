#ifndef __RFID_H__
#define __RFID_H__

/*
 * RFID 模块 - MFRC522 串口通信
 *
 * 基于 RK3568 串口 /dev/ttyS0 与 MFRC522 模块通信
 * 实现 Mifare Classic 1K/4K 卡片的完整读写协议
 *
 * 使用流程：
 *   rfid_init() → rfid_read_card() → ... → rfid_deinit()
 *
 * 卡号设计：
 *   RFID 读取的 UID 为 4 字节十六进制，
 *   拼接为 32 位无符号整数后作为用户可见的十进制卡号
 */

#include <stdint.h>

/*
 * rfid_init - 打开并初始化串口
 * 返回：0=成功, -1=失败
 *
 * 配置：/dev/ttyS0, 9600-8N1, 原始模式
 */
int rfid_init(void);

/*
 * rfid_deinit - 关闭串口
 */
void rfid_deinit(void);

/*
 * rfid_read_card - 刷卡：寻卡→防碰撞→选卡
 * @card_number: [输出] 十进制卡号（4字节UID拼接为32位整数）
 *
 * 返回：0=成功, -1=失败（超时/无卡/错误）
 *
 * 内部重试3次，每次间隔100ms
 */
int rfid_read_card(uint32_t *card_number);

/*
 * rfid_write_block - 写入数据到卡片指定块
 * @block: 块号 (Mifare Classic 1K: 0~63)
 * @data:  待写入的16字节数据
 *
 * 返回：0=成功, -1=失败
 * 注意：调用前必须先通过 rfid_read_card 完成选卡
 */
int rfid_write_block(uint8_t block, const uint8_t *data);

/*
 * rfid_read_block - 从卡片指定块读取数据
 * @block: 块号
 * @data:  [输出] 读取到的16字节数据
 *
 * 返回：0=成功, -1=失败
 * 注意：调用前必须先通过 rfid_read_card 完成选卡
 */
int rfid_read_block(uint8_t block, uint8_t *data);

#endif /* __RFID_H__ */

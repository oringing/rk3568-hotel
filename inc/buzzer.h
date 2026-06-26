#ifndef __BUZZER_H__
#define __BUZZER_H__

/*
 * 蜂鸣器模块 - GPIO sysfs 控制
 * GPIO111 -> 蜂鸣器
 *
 * 使用前必须先调用 buzz_init()
 * 程序退出时调用 buzz_off() 确保GPIO拉低（配合信号处理）
 */

void buzz_init(void);		/* 导出GPIO111并设为输出 */
void buzz_ctrl(int on);		/* 1=响  0=停 */
void buzz_off(void);		/* 确保关闭（用于信号处理） */

/* 预置提示音 */
void buzz_di(void);		/* 嘀一声 (成功) */
void buzz_didi(void);		/* 嘀嘀 (警告) */
void buzz_dididi(void);		/* 嘀嘀嘀 (失败) */
void buzz_longdi(void);		/* 长嘀 (重要确认) */

#endif /* __BUZZER_H__ */

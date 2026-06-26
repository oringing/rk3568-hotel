#ifndef __LED_H__
#define __LED_H__

/*
 * LED 控制模块 - GPIO sysfs
 *
 * GPIO120 = LED0  (系统运行指示)
 * GPIO121 = LED1  (刷卡成功)
 * GPIO123 = LED2  (刷卡失败)
 * GPIO124 = LED3  (等待/处理中)
 *
 * 使用前必须先调用 led_init()
 * id 参数：0~3 分别对应四个LED, -1=全部
 */

void led_init(void);			/* 导出所有LED GPIO并设为输出 */
void led_ctrl(int id, int on);		/* 1=亮 0=灭, id:-1=全部 */
void led_all_off(void);			/* 关闭所有LED（用于信号处理） */

#endif /* __LED_H__ */

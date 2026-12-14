#ifndef __BSP_KEY_BEEP_EXTI_H
#define __BSP_KEY_BEEP_EXTI_H

/*
 * 外部中断版 KEY1/KEY2 控制模块（独立模块，不影响原 bsp_key_beep.c）
 *   KEY1(PA0)     按一下 -> 启动/停止七色灯循环
 *   KEY2(PC13)    按住   -> 蜂鸣器“滴滴”响，松开停止
 *
 * 用法：
 *   KeyBeepExti_Init();              // 上电初始化一次
 *   while (1) { KeyBeepExti_Process(); }   // 主循环里反复调用
 */

void KeyBeepExti_Init(void);
void KeyBeepExti_Process(void);

#endif /* __BSP_KEY_BEEP_EXTI_H */

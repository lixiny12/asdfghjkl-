#ifndef __BSP_KEY_BEEP_H
#define __BSP_KEY_BEEP_H

/*
 * KEY1 / KEY2 / RGB / BEEP 模块
 * ---------------------------------------------------------------------------
 * 硬件（野火指南者 STM32F103VET6，依据原理图）：
 *   KEY1  = PA0   按下为高电平
 *   KEY2  = PC13  按下为高电平
 *   BEEP  = PA8   高电平响
 *   RGB   = PB5(红) / PB0(绿) / PB1(蓝)，共阳，低电平亮，TIM3 PWM
 *
 * 本模块只操作寄存器，不依赖 STM32 标准库，也不需要包含 stm32f10x.h。
 *
 * 用法：
 *   int main(void)
 *   {
 *       KeyBeep_Init();
 *       while (1) {
 *           KeyBeep_Process();   // 内部约 1ms 一次，非阻塞
 *       }
 *   }
 */

/* 初始化 GPIO / TIM3 / 状态变量，调用一次 */
void KeyBeep_Init(void);

/* 周期调用（约 1ms 一次）：按键扫描、七色灯节奏、蜂鸣器节奏 */
void KeyBeep_Process(void);

#endif /* __BSP_KEY_BEEP_H */

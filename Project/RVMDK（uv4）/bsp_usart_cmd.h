#ifndef __BSP_USART_CMD_H
#define __BSP_USART_CMD_H

#include <stdint.h>

/*
 * 串口命令控制模块（全新独立文件，不影响 main.c / bsp_key_beep*.c /
 * bsp_usart_echo.c / app_main*.c 等任何原有文件）
 * ---------------------------------------------------------------------------
 * 野火指南者 STM32F103VET6（原理图 "USB转串口"、RGB LED、BEEP 页）：
 *   J11 USB-MINI -> CH340G(U6) -> PA9 = USART1_TX, PA10 = USART1_RX
 *   RGB LED（共阳，低电平亮）：PB5=红, PB0=绿, PB1=蓝
 *   BEEP = PA8，S8550(PNP) 驱动，低电平响
 *
 * 时钟：SysTick 内核定时器 1ms 中断，取代之前模块里 Delay_ms(1) 粗略循环时基。
 *       灯和蜂鸣器的动作节拍都是 100ms，共用这个 SysTick 时基，主循环非阻塞。
 * 串口：115200 8N1，USART1 接收中断只入队，命令在主循环里执行。
 *
 * 命令（串口助手敲一个字符即可，不用回车，一次只发一个字符）：
 *   '1'  灯亮（RGB 全亮 = 白光，之后按 100ms 亮 / 100ms 灭闪）
 *   '2'  灯灭
 *   '3'  蜂鸣器响（之后按 100ms 响 / 100ms 停）
 *   '4'  蜂鸣器灭
 *   '0'  全灭（灯灭 + 蜂鸣器停）
 * 注意：一次发 "1234" 会把 4 条命令依次执行完，最终状态是全灭，看着像没反应。
 *
 * 用法：
 *   UsartCmd_Init();
 *   while (1) { UsartCmd_Process(); }
 */

void     UsartCmd_Init(void);
void     UsartCmd_Process(void);
uint32_t UsartCmd_GetTick(void);   /* SysTick 毫秒计数，可供别的模块读时基 */

#endif /* __BSP_USART_CMD_H */

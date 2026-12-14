#ifndef __BSP_USART_ECHO_H
#define __BSP_USART_ECHO_H

/*
 * 串口 Echo 回显模块（全新独立文件，不影响 main.c / bsp_key_beep*.c 等任何原文件）
 * ---------------------------------------------------------------------------
 * 野火指南者 STM32F103VET6，原理图 "USB转串口" 一页：
 *   USB-MINI -> CH340G(U6) -> PA9 = USART1_TX, PA10 = USART1_RX
 *   板载 CH340G 的 TXD/RXD 直连 PA10/PA9，无重映射、无硬件流控。
 *
 * 参数：115200, 8 数据位, 1 停止位, 无校验(8N1)
 * 方式（char 型版）：只用一个 char 变量，没有数组/缓冲。
 *       USART1 接收中断(RXNEIE) 里每收到一个字节就覆盖这个 char；
 *       空闲中断(IDLEIE) 判定一帧发完，主循环才把变量里剩下的
 *       最后一个字符回显一次。所以发 12345 只看到 5。
 *       想改成整串回显，把 bsp_usart_echo.c.bak_before_char 覆盖回来即可。
 *
 * 用法：
 *   UsartEcho_Init();
 *   while (1) { UsartEcho_Process(); }
 *
 * 接口与本工程其它模块完全独立（函数名前缀 UsartEcho_），
 * 只与 app_main_usart_echo.c 配套使用。
 */

void UsartEcho_Init(void);
void UsartEcho_Process(void);

#endif /* __BSP_USART_ECHO_H */

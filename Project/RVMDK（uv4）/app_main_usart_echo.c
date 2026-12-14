/**
 * app_main_usart_echo.c —— 串口 Echo 版模块入口（独立文件，不影响原 main.c）
 * ---------------------------------------------------------------------------
 * 调用 bsp_usart_echo 模块：
 *   USB-MINI -> CH340G -> USART1(PA9 TX / PA10 RX)，115200 8N1
 *   上位机发什么，板子原样发回什么（Echo）。
 *   接收由 USART1 中断完成，中断里只入队，回显在 UsartEcho_Process() 里做。
 *
 * 切换程序（Keil 文件级开关，不改任何文件内容）：
 *   跑本程序  ：app_main_usart_echo.c = Include in Target Build ✔，其余 main ✘
 *   跑中断按键：app_main_exti.c ✔，app_main_usart_echo.c ✘
 *   跑原程序  ：main.c ✔，其余 app_main*.c ✘
 */

#include "bsp_usart_echo.h"

int main(void)
{
    UsartEcho_Init();

    while (1) {
        UsartEcho_Process();   /* 非阻塞：缓冲空就直接返回 */
    }
}

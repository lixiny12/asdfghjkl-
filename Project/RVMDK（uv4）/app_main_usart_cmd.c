v/**
 * app_main_usart_cmd.c —— SysTick + 串口命令控制 版模块入口（独立文件，不影响原 main.c）
 * ---------------------------------------------------------------------------
 * 调用 bsp_usart_cmd 模块：
 *   串口助手敲 1 灯亮 / 2 灯灭 / 3 蜂鸣器响 / 4 蜂鸣器灭 / 0 全灭
 *   时钟由 SysTick 1ms 中断提供，取代之前的 Delay_ms 空循环时基。
 *
 * 切换程序（Keil 文件级开关，不改任何文件内容）：
 *   跑本程序  ：app_main_usart_cmd.c ✔，其余 app_main*.c / main.c ✘
 *   跑上一版  ：app_main_usart_echo.c ✔（同时把 bsp_usart_echo.c ✔、
 *              app_main_usart_cmd.c 与本模块一起 ✘）
 *   跑原程序  ：main.c ✔，其余 app_main*.c ✘
 */

#include "bsp_usart_cmd.h"

int main(void)
{
    UsartCmd_Init();

    while (1) {
        UsartCmd_Process();   /* 非阻塞：命令与蜂鸣器节奏都靠 SysTick 时基 */
    }
}

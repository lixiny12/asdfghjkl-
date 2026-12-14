/**
 * app_main_exti.c —— 外部中断版模块入口（独立文件，不影响原 main.c）
 * ---------------------------------------------------------------------------
 * 调用 bsp_key_beep_exti 模块：
 *   KEY1(PA0)   按一下：启动/停止七色灯循环（200ms/色）
 *   KEY2(PC13)  按住  ：蜂鸣器 PA8 “滴滴”响，松开停止
 *
 * 按键由 EXTI0 / EXTI15_10 外部中断接管，中断里只清标志+置事件标志，
 * 实际动作在 KeyBeepExti_Process() 里完成。
 *
 * 切换程序（Keil 文件级开关，不改任何文件内容）：
 *   跑本程序  ：app_main_exti.c = Include in Target Build ✔，main.c ✘
 *   跑原程序  ：main.c ✔，app_main_exti.c ✘
 */

#include "bsp_key_beep_exti.h"

int main(void)
{
    KeyBeepExti_Init();

    while (1) {
        KeyBeepExti_Process();   /* 约 1ms 一次，非阻塞 */
    }
}

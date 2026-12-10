/**
 * app_main.c —— 新模块入口
 * ---------------------------------------------------------------------------
 * 原 main.c 保持不变；本文件用 bsp_key_beep 模块实现：
 *   KEY1(PA0)  按一下：启动/停止七色灯循环（200ms/色）
 *   KEY2(PC13) 按住：蜂鸣器 PA8 “滴滴”响，松开停止
 *
 * Keil 操作：
 *   1. 把原来的 .\main.c 从工程中移除或右键 Options -> 勾选 "Exclude File from Build"
 *      （文件本身不要删、不要改）
 *   2. 把 app_main.c 和 bsp_key_beep.c 加入工程
 *   3. 编译下载
 */

#include "bsp_key_beep.h"

int main(void)
{
    KeyBeep_Init();

    while (1) {
        KeyBeep_Process();   /* 内部约 1ms 一次，非阻塞 */
    }
}

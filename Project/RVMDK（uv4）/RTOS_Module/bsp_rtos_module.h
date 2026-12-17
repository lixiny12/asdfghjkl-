/**
 * ************************************************************************
 * bsp_rtos_module.h —— FreeRTOS_Module 模块头文件
 * ---------------------------------------------------------------------------
 * 模块目录：Project/RVMDK（uv4）/RTOS_Module/
 *   bsp_rtos_module.c   全部应用代码 + 5 个任务 + main() + USART1_IRQHandler
 *   bsp_rtos_module.h   本文件（模块说明与版本）
 *   FreeRTOSConfig.h    FreeRTOS V9.0.0 内核配置（模块自带副本）
 *
 * 本模块是一个自包含的独立模板：工程里只要把 bsp_rtos_module.c 的
 * "Include in Target Build" 打开、其它入口文件关掉即可运行，互不影响。
 * 原有 main.c、bsp_*.c、app_main*.c、*_all_in_one.c 全部保持不动。
 *
 * 任务一览（详见 bsp_rtos_module.c）：
 *   vTaskCmd    优先级3  命令队列分发（串口/按键），控制 LED 与蜂鸣器
 *   vTaskKey    优先级3  20ms 扫描 KEY1(PA0)/KEY2(PC13)
 *   vTaskLed    优先级2  LED 100ms 节拍（可切七色循环）
 *   vTaskBeep   优先级2  蜂鸣器 100ms 节拍
 *   vTaskDHT11  优先级2  每 2s 读 DHT11 并经 USART1 上报温湿度
 *
 * 时钟：FreeRTOS 接管 SysTick 做 1ms 内核 tick（xPortSysTickHandler），
 *       DHT11 微秒时序由 TIM2 自由计数器（1MHz）提供，读期间进临界区。
 * 注意：不要再自行定义 SysTick_Handler，也不要定义 PendSV_Handler / SVC_Handler。
 * ************************************************************************
 */

#ifndef __BSP_RTOS_MODULE_H
#define __BSP_RTOS_MODULE_H

#define RTOS_MODULE_VERSION   "FreeRTOS V9.0.0 / 5 tasks / 1 file"

/* 可调参数集中在 bsp_rtos_module.c 开头的「可改的参数」区：
 *   FRT_LED_PERIOD_MS / FRT_BEEP_PERIOD_MS / FRT_DHT_PERIOD_MS
 *   FRT_SEVEN_COLOR / FRT_BANNER / BEEP_ACTIVE_LOW
 * 换硬件引脚改同文件里的 GPIO / RCC 宏即可。 */

#endif /* __BSP_RTOS_MODULE_H */

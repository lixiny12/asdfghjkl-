/*
 * FreeRTOSConfig.h —— 野火指南者 STM32F103ZET6 + FreeRTOS V9.0.0 + Keil MDK
 * ---------------------------------------------------------------------------
 * 【RTOS_Module 模块内副本】内容同 User/FreeRTOSConfig.h，两份都不改动；
 * IncludePath 把本模块目录放在最前，编译时用的是这一份。
 * 参照官方 Demo/CORTEX_STM32F103_Keil/FreeRTOSConfig.h，按本项目 72MHz 调整。
 *
 * 关键点：CM3 移植层 port.c 里的 vPortSVCHandler / xPortPendSVHandler /
 * xPortSysTickHandler 三个异常服务函数，通过下面的宏映射到启动文件
 * startup_stm32f10x_hd.s 的向量名 SVC_Handler / PendSV_Handler / SysTick_Handler。
 * 启动文件里这三个是 [WEAK]，port.c 编译出的强符号会覆盖它们，
 * 因此无需修改启动文件。
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* ------------------------- 内核基本配置 ---------------------------------- */
#define configUSE_PREEMPTION              1
#define configUSE_IDLE_HOOK               0
#define configUSE_TICK_HOOK               0
#define configUSE_TRACE_FACILITY          0
#define configUSE_16_BIT_TICKS            0
#define configIDLE_SHOULD_YIELD           1

#define configCPU_CLOCK_HZ                ( ( unsigned long ) 72000000 )
#define configTICK_RATE_HZ                ( ( TickType_t ) 1000 )
#define configMAX_PRIORITIES              ( 5 )
#define configMINIMAL_STACK_SIZE          ( ( unsigned short ) 128 )
#define configTOTAL_HEAP_SIZE             ( ( size_t ) ( 20 * 1024 ) )
#define configMAX_TASK_NAME_LEN           ( 16 )

/* 队列 / 互斥量 / 信号量 */
#define configUSE_MUTEXES                 1
#define configUSE_COUNTING_SEMAPHORES     1
#define configUSE_RECURSIVE_MUTEXES       0
#define configUSE_TIMERS                  0   /* 不加入 timers.c */
#define configUSE_CO_ROUTINES             0
#define configMAX_CO_ROUTINE_PRIORITIES   ( 2 )

/* 需要用到的 API */
#define INCLUDE_vTaskPrioritySet          1
#define INCLUDE_uxTaskPriorityGet         1
#define INCLUDE_vTaskDelete               1
#define INCLUDE_vTaskSuspend              1
#define INCLUDE_vTaskDelayUntil           1
#define INCLUDE_vTaskDelay                1
#define INCLUDE_xTaskGetTickCount         1
#define INCLUDE_xTaskGetSchedulerState    0

/* ---------------------- Cortex-M3 中断优先级 ------------------------------ */
/* 数值按 NVIC 原始优先级（低 4 位无效，故写成 <<4 后的值）。
 * 255 = 优先级 15（最低），191 = 0xB0 = 优先级 11。
 * 只有优先级数值 >= 11 的中断才允许调用 xQueueSendFromISR 等 FromISR API。 */
#define configKERNEL_INTERRUPT_PRIORITY            255
#define configMAX_SYSCALL_INTERRUPT_PRIORITY       191
#define configLIBRARY_KERNEL_INTERRUPT_PRIORITY    15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 11

/* ------------------- 异常向量映射（不改启动文件） ------------------------- */
#define vPortSVCHandler        SVC_Handler
#define xPortPendSVHandler     PendSV_Handler
#define xPortSysTickHandler    SysTick_Handler

#endif /* FREERTOS_CONFIG_H */

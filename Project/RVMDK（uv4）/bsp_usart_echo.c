/**
 * ************************************************************************
 * bsp_usart_echo.c —— 串口(USART1) Echo 回显模块【char 型单变量版】
 * ---------------------------------------------------------------------------
 * 【效果】上位机一次发一串数字（例如 12345），板子只回显最后一个字符 5。
 * 【原因】只用一个 char 变量：每收到一个字节就覆盖它，一帧发完(IDLE 空闲中断)
 *         才把变量里剩下的那个字符发回去。这就是 char 型变量"只留最后一个"。
 *
 * 对比：改之前的环形缓冲版（备份 bsp_usart_echo.c.bak_before_char）用
 *       char 数组把每个字节都存下来，所以是整串回显。接口完全一样，
 *       想换回来直接把备份覆盖回本文件即可，入口和工程都不用改。
 *
 * 野火指南者 STM32F103VET6（原理图 "USB转串口" 页）：
 *   J11 USB-MINI -> U6 CH340G -> PA9(USART1_TX) / PA10(USART1_RX)
 *   PA9  复用推挽输出 50MHz
 *   PA10 上拉输入（CH340G 空闲为高，上拉可防悬空乱码）
 *   USART1 默认不重映射，AFIO_MAPR 的 USART1_REMAP 复位为 0，无需动 AFIO。
 *
 * 时钟：system_stm32f10x.c 里已定义 SYSCLK_FREQ_72MHz，
 *       RCC_CFGR 的 PPRE2 复位为 0（PCLK2 不分频），故 PCLK2 = 72MHz。
 *       BRR = 72000000 / 115200 = 625 = 0x271（整除，零波特率误差）。
 *
 * 纯寄存器实现，不调用 STM32 标准库，也不需要往工程里加 stm32f10x_usart.c。
 * 中断服务函数名 USART1_IRQHandler 与 startup_stm32f10x_hd.s 向量表一致。
 * ************************************************************************
 */

#include <stdint.h>
#include "bsp_usart_echo.h"

/* --------------------------- 可改的参数 ----------------------------------- */
#define USART_ECHO_PCLK2        72000000UL  /* PCLK2 = 72MHz */
#define USART_ECHO_BAUD          115200UL   /* 常用 9600 / 115200 */
#define USART_CHAR_ECHO_NEWLINE  1u         /* 1=回显后补 \r\n 换行；0=只发那个字符 */
#define USART_ECHO_BANNER       1u         /* 1=上电发一句提示，便于验证；0=纯 echo */

/* --------------------------- 寄存器地址 ----------------------------------- */
#define RCC_BASE              0x40021000UL
#define GPIOA_BASE            0x40010800UL
#define USART1_BASE            0x40013800UL
#define NVIC_BASE             0xE000E000UL

#define RCC_APB2ENR           (*(volatile uint32_t *)(RCC_BASE    + 0x18UL))
#define GPIOA_CRH             (*(volatile uint32_t *)(GPIOA_BASE  + 0x04UL))
#define GPIOA_ODR             (*(volatile uint32_t *)(GPIOA_BASE  + 0x0CUL))

#define USART1_SR              (*(volatile uint32_t *)(USART1_BASE + 0x00UL))
#define USART1_DR             (*(volatile uint32_t *)(USART1_BASE + 0x04UL))
#define USART1_BRR            (*(volatile uint32_t *)(USART1_BASE + 0x08UL))
#define USART1_CR1            (*(volatile uint32_t *)(USART1_BASE + 0x0CUL))
#define USART1_CR2            (*(volatile uint32_t *)(USART1_BASE + 0x10UL))
#define USART1_CR3            (*(volatile uint32_t *)(USART1_BASE + 0x14UL))

#define NVIC_ISER1            (*(volatile uint32_t *)(NVIC_BASE   + 0x104UL)) /* IRQ 32~63 */

/* ----------------------------- 位定义 ------------------------------------- */
#define RCC_IOPAEN            (1UL << 2)
#define RCC_USART1EN          (1UL << 14)

#define SR_IDLE               (1UL << 4)   /* 总线空闲：一帧数据发完了 */
#define SR_RXNE               (1UL << 5)   /* 接收寄存器非空 */
#define SR_TXE                (1UL << 7)   /* 发送数据寄存器空 */

#define CR1_RE                (1UL << 2)   /* 接收使能 */
#define CR1_TE                (1UL << 3)   /* 发送使能 */
#define CR1_IDLEIE            (1UL << 4)   /* 空闲中断使能 */
#define CR1_RXNEIE            (1UL << 5)   /* 接收中断使能 */
#define CR1_UE                (1UL << 13)  /* USART 使能 */

#define USART1_IRQn           37u          /* STM32F10x 中 USART1 全局中断号 */
#define NVIC_ISER1_USART1     (1UL << (USART1_IRQn - 32u))

/* -------------------- 中断与主循环之间传递的数据 -------------------------- */
/* 关键点：只有【一个 char 变量】，没有数组、没有缓冲。
 * 每收到一个字节就覆盖一次，所以一帧结束后它里面只剩最后一个字符。 */
static volatile char    s_last_char    = '\0';  /* 被反复覆盖的那个 char */
static volatile uint8_t s_frame_active = 0u;   /* 本帧是否收到过数据 */
static volatile uint8_t s_frame_done   = 0u;   /* 一帧结束，通知主循环回显 */

/* ------------------------------ 内部函数 ---------------------------------- */
static void UsartEcho_SendByte(uint8_t ch)
{
    while ((USART1_SR & SR_TXE) == 0UL) { }   /* 等上一个字节挪到移位寄存器 */
    USART1_DR = (uint32_t)ch;
}

static void UsartEcho_SendString(const char *str)
{
    while (*str != '\0') {
        UsartEcho_SendByte((uint8_t)*str);
        str++;
    }
}

/* ------------------------------ 对外接口 ---------------------------------- */
void UsartEcho_Init(void)
{
    /* 1. 开时钟：GPIOA + USART1（USART1 挂在 APB2 / PCLK2） */
    RCC_APB2ENR |= RCC_IOPAEN | RCC_USART1EN;

    /* 2. 配引脚。PA9/PA10 属于 CRH：
     *    pin9  -> CRH bits[7:4]，pin10 -> CRH bits[11:8]
     *    PA9  = 0xB: MODE=11(输出 50MHz) CNF=10(复用推挽)
     *    PA10 = 0x8: MODE=00(输入)      CNF=10(上拉/下拉)
     * 先整段清零再赋值，避免碰 PA8(BEEP) 等其它引脚。 */
    GPIOA_CRH &= ~(0xFFUL << 4);
    GPIOA_CRH |=  (0xBUL << 4);
    GPIOA_CRH |=  (0x8UL << 8);
    GPIOA_ODR |=  (1UL << 10);             /* ODR=1 选上拉 */

    /* 3. 配 USART1：8N1、无硬件流控、接收中断 + 空闲中断 */
    USART1_CR1 = 0UL;                      /* 配置期间先关 USART */
    USART1_CR2 = 0UL;                      /* 1 个停止位 */
    USART1_CR3 = 0UL;                      /* 无 RTS/CTS 硬件流控 */
    USART1_BRR = (USART_ECHO_PCLK2 / USART_ECHO_BAUD);  /* 115200 -> 625 */
    USART1_CR1 = CR1_RE | CR1_TE | CR1_RXNEIE | CR1_IDLEIE | CR1_UE;

    /* 4. 开 NVIC 中断（ISER 写 1 才置位，写 0 无影响） */
    NVIC_ISER1 = NVIC_ISER1_USART1;

#if USART_ECHO_BANNER
    /* 上电提示，串口助手能看到就说明程序已跑起来 */
    UsartEcho_SendString("USART1 Char Echo Ready 115200 8N1\r\n");
#endif
}

void UsartEcho_Process(void)
{
    char c;

    if (s_frame_done != 0u) {
        s_frame_done = 0u;
        c = s_last_char;                   /* 只取那个被覆盖到最后的 char */

        UsartEcho_SendByte((uint8_t)c);
#if USART_CHAR_ECHO_NEWLINE
        UsartEcho_SendString("\r\n");       /* 换行，方便看清"只回了一个字符" */
#endif
    }
}

/* --------------------------- 中断服务函数 --------------------------------- */
void USART1_IRQHandler(void)
{
    uint32_t sr;

    sr = USART1_SR;                         /* 先读 SR；清除 IDLE 需要"读 SR 再读 DR" */

    if ((sr & SR_RXNE) != 0UL) {
        /* 读 DR 清 RXNE。只赋给同一个 char 变量 -> 前一个字符被覆盖 */
        s_last_char = (char)(USART1_DR & 0xFFU5L);
        s_frame_active = 1u;
    } else if ((sr & SR_IDLE) != 0UL) {
        /* 本帧已无新数据，读 DR 完成 IDLE 标志的清除序列 */
        (void)USART1_DR;
    }

    if ((sr & SR_IDLE) != 0UL) {
        if (s_frame_active != 0u) {
            s_frame_done   = 1u;            /* 通知主循环：可以回显最后一个字符了 */
            s_frame_active = 0u;
        }
    }
}

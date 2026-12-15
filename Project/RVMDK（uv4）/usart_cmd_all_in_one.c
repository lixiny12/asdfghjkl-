/**
 * ************************************************************************
 * usart_cmd_all_in_one.c —— 单文件模板：SysTick + 串口命令（实现、中断、main 全在这一个文件）
 * ---------------------------------------------------------------------------
 * 【全新单文件模板：原有 main.c、bsp_key_beep*.c、bsp_usart_echo.c、
 *   bsp_usart_cmd.c/.h、app_main*.c 全部保持不动，互不影响】
 *【本文件自带 main()，工程里只需让这一个 .c 参与编译，其余入口文件关掉】
 *
 * 命令（串口助手敲单个字符，无需回车）：
 *   '1'  灯亮   '2'  灯灭   '3'  蜂鸣器响   '4'  蜂鸣器灭   '0'  全灭
 *
 * 【灯和蜂鸣器都是 100ms，由 SysTick 驱动】
 *   '1' 启动灯：100ms 亮 / 100ms 灭地闪；'3' 启动蜂鸣器：100ms 响 / 100ms 停。
 *   两者共用 CMD_PERIOD_MS=100 与 s_ms_ticks 时基，主循环非阻塞，无空循环延时。
 *   想改成"只亮/只响 100ms 就自动停"，把 CMD_ONESHOT 改成 1。
 *   想改成常亮/一直响，把 CMD_LED_PULSE 或 CMD_BEEP_PULSE 改成 0。
 *
 * 【用 SysTick 代替之前的时钟】
 *   之前 bsp_key_beep.c / bsp_key_beep_exti.c 里是
 *       while(1) { Delay_ms(1); s_tick++; ... }   （空循环凑出来的假时钟，
 *       时长随主频和优化等级变化，且白占 CPU）
 *   本模块改用 Cortex-M3 内核 SysTick：HCLK=72MHz，LOAD=71999，
 *       TICKINT 每 1ms 进一次 SysTick_Handler，s_ms_ticks++。
 *   所有定时判断都基于这个毫秒计数，主循环非阻塞。
 *
 * 野火指南者 STM32F103VET6（原理图）：
 *   USB转串口：J11 USB-MINI -> U6 CH340G -> PA9(USART1_TX) / PA10(USART1_RX)
 *   RGB LED ：共阳接 3V3，PB5=红 / PB0=绿 / PB1=蓝，低电平点亮（三色全亮=白）
 *   BEEP    ：PA8，实测高电平响 / 低电平停（BEEP_ACTIVE_LOW=0）
 *   时钟    ：system_stm32f10x.c 已定义 SYSCLK_FREQ_72MHz，
 *            PCLK2 不分频 = 72MHz，BRR = 72000000/115200 = 625（零误差）
 *
 * 纯寄存器实现，不调用 STM32 标准库，不用往工程里加 stm32f10x_usart.c。
 * 中断服务函数名 SysTick_Handler / USART1_IRQHandler 与启动文件向量表一致。
 * ************************************************************************
 */

#include <stdint.h>
/* 单文件模板：不依赖 bsp_usart_cmd.h 等自定义头文件，只需 <stdint.h> */

/* --------------------------- 可改的参数 ----------------------------------- */
#define CMD_HCLK             72000000UL  /* HCLK = SYSCLK = 72MHz */
#define CMD_SYSTICK_HZ       1000UL      /* SysTick 中断频率：1000Hz = 1ms */
#define CMD_BAUD             115200UL
#define CMD_RX_SIZE          16u         /* 命令队列，必须是 2 的幂 */
#define CMD_PERIOD_MS        100u        /* 灯和蜂鸣器共用的节拍：100ms */
#define CMD_LED_PULSE        1u         /* 1='1' 后按节拍闪烁；0=常亮 */
#define CMD_BEEP_PULSE       1u         /* 1='3' 后按节拍滴滴响；0=一直响 */
#define CMD_ONESHOT          0u         /* 1=只亮/只响一个 100ms 就自动停 */
#define CMD_ECHO_REPLY       1u         /* 1=执行命令后回一句提示，便于验证 */
#define CMD_BANNER           1u         /* 1=上电打印命令说明 */
#define BEEP_ACTIVE_LOW      0u         /* 板子实测：PA8 高电平响、低电平停 */

/* --------------------------- 寄存器地址 ----------------------------------- */
#define RCC_BASE             0x40021000UL
#define GPIOA_BASE           0x40010800UL
#define GPIOB_BASE           0x40010C00UL
#define USART1_BASE           0x40013800UL
#define NVIC_BASE            0xE000E000UL
#define SYSTICK_BASE          0xE000E010UL

#define RCC_APB2ENR          (*(volatile uint32_t *)(RCC_BASE     + 0x18UL))
#define GPIOA_CRH            (*(volatile uint32_t *)(GPIOA_BASE   + 0x04UL))
#define GPIOA_ODR            (*(volatile uint32_t *)(GPIOA_BASE   + 0x0CUL))
#define GPIOA_BSRR           (*(volatile uint32_t *)(GPIOA_BASE   + 0x10UL))
#define GPIOB_CRL            (*(volatile uint32_t *)(GPIOB_BASE   + 0x00UL))
#define GPIOB_BSRR           (*(volatile uint32_t *)(GPIOB_BASE   + 0x10UL))

#define USART1_SR            (*(volatile uint32_t *)(USART1_BASE  + 0x00UL))
#define USART1_DR            (*(volatile uint32_t *)(USART1_BASE  + 0x04UL))
#define USART1_BRR           (*(volatile uint32_t *)(USART1_BASE  + 0x08UL))
#define USART1_CR1           (*(volatile uint32_t *)(USART1_BASE  + 0x0CUL))
#define USART1_CR2           (*(volatile uint32_t *)(USART1_BASE  + 0x10UL))
#define USART1_CR3           (*(volatile uint32_t *)(USART1_BASE  + 0x14UL))

#define NVIC_ISER1           (*(volatile uint32_t *)(NVIC_BASE    + 0x104UL)) /* IRQ 32~63 */

#define SYSTICK_CTRL         (*(volatile uint32_t *)(SYSTICK_BASE + 0x00UL))
#define SYSTICK_LOAD         (*(volatile uint32_t *)(SYSTICK_BASE + 0x04UL))
#define SYSTICK_VAL          (*(volatile uint32_t *)(SYSTICK_BASE + 0x08UL))

/* ----------------------------- 位定义 ------------------------------------- */
#define RCC_IOPAEN           (1UL << 2)
#define RCC_IOPBEN           (1UL << 3)
#define RCC_USART1EN         (1UL << 14)

#define SR_RXNE              (1UL << 5)
#define SR_TXE               (1UL << 7)

#define CR1_RE               (1UL << 2)
#define CR1_TE               (1UL << 3)
#define CR1_RXNEIE           (1UL << 5)
#define CR1_UE               (1UL << 13)

#define USART1_IRQn          37u
#define NVIC_ISER1_USART1    (1UL << (USART1_IRQn - 32u))

#define SYSTICK_ENABLE       (1UL << 0)
#define SYSTICK_TICKINT      (1UL << 1)
#define SYSTICK_CLKSOURCE    (1UL << 2)   /* 1=内核时钟 HCLK，0=HCLK/8 */

/* LED 共阳：BSRR 高 16 位写 1 -> 输出低 -> 亮 */
#define LED_R_PIN            (1UL << 5)
#define LED_G_PIN            (1UL << 0)
#define LED_B_PIN            (1UL << 1)
#define LED_ALL              (LED_R_PIN | LED_G_PIN | LED_B_PIN)
#define LED_ON()             (GPIOB_BSRR = (LED_ALL << 16))
#define LED_OFF()            (GPIOB_BSRR =  LED_ALL)

#define BEEP_PIN             (1UL << 8)
#if BEEP_ACTIVE_LOW
#define BEEP_ON()            (GPIOA_BSRR = (BEEP_PIN << 16))  /* 输出低 = 响 */
#define BEEP_OFF()           (GPIOA_BSRR =  BEEP_PIN)         /* 输出高 = 停 */
#else
#define BEEP_ON()            (GPIOA_BSRR =  BEEP_PIN)
#define BEEP_OFF()           (GPIOA_BSRR = (BEEP_PIN << 16))
#endif

#define CMD_RX_MASK          (uint8_t)(CMD_RX_SIZE - 1u)

/* -------------------- 中断与主循环之间传递的数据 -------------------------- */
static volatile uint32_t s_ms_ticks   = 0UL;    /* SysTick 1ms 时基 */
static volatile uint8_t  s_cmd_buf[CMD_RX_SIZE];
static volatile uint8_t  s_cmd_head   = 0u;     /* 中断写 */
static volatile uint8_t  s_cmd_tail   = 0u;     /* 主循环写 */

static uint8_t  s_led_enable  = 0u;             /* '1' 置 1，'2'/'0' 清 0 */
static uint8_t  s_led_level   = 0u;             /* 闪烁的当前电平 */
static uint32_t s_led_tick    = 0UL;            /* 上次翻转的 SysTick 时刻 */

static uint8_t  s_beep_enable = 0u;             /* '3' 置 1，'4'/'0' 清 0 */
static uint8_t  s_beep_level  = 0u;             /* 滴滴响的当前电平 */
static uint32_t s_beep_tick   = 0UL;            /* 上次翻转的 SysTick 时刻 */

/* ------------------------------ 内部函数 ---------------------------------- */
static void Cmd_SendByte(uint8_t ch)
{
    while ((USART1_SR & SR_TXE) == 0UL) { }
    USART1_DR = (uint32_t)ch;
}

static void Cmd_Reply(const char *str)
{
#if CMD_ECHO_REPLY
    while (*str != '\0') {
        Cmd_SendByte((uint8_t)*str);
        str++;
    }
#else
    (void)str;
#endif
}

/* 基于 SysTick 的精确毫秒延时（初始化时用；主循环不阻塞） */
static void Cmd_DelayMs(uint32_t ms)
{
    uint32_t start = s_ms_ticks;
    while ((uint32_t)(s_ms_ticks - start) < ms) { }
}

/* 灯的 100ms 节拍：由 SysTick 的 s_ms_ticks 判定，不占用 CPU 空等 */
static void Cmd_LedPulsed(void)
{
    if ((s_led_enable == 0u) ||
        ((uint32_t)(s_ms_ticks - s_led_tick) < CMD_PERIOD_MS)) {
        return;
    }
#if CMD_ONESHOT
    s_led_enable = 0u;
    LED_OFF();                              /* 只亮 100ms 后自动灭 */
#else
    s_led_tick  = s_ms_ticks;
    s_led_level = (uint8_t)(s_led_level == 0u);
    if (s_led_level != 0u) {
        LED_ON();
    } else {
        LED_OFF();
    }
#endif
}

/* 蜂鸣器的 100ms 节拍：同上，与灯共用一个 SysTick 时基 */
static void Cmd_BeepPulsed(void)
{
    if ((s_beep_enable == 0u) ||
        ((uint32_t)(s_ms_ticks - s_beep_tick) < CMD_PERIOD_MS)) {
        return;
    }
#if CMD_ONESHOT
    s_beep_enable = 0u;
    BEEP_OFF();                             /* 只响 100ms 后自动停 */
#else
    s_beep_tick  = s_ms_ticks;
    s_beep_level = (uint8_t)(s_beep_level == 0u);
    if (s_beep_level != 0u) {
        BEEP_ON();
    } else {
        BEEP_OFF();
    }
#endif
}

static void Cmd_Execute(uint8_t ch)
{
    switch (ch) {
    case '1':
        s_led_enable = 1u;
        s_led_level  = 1u;
        s_led_tick   = s_ms_ticks;
        LED_ON();                           /* 先立即亮，节奏由 Process() 按 SysTick 维持 */
        Cmd_Reply("LED ON\r\n");
        break;
    case '2':
        s_led_enable = 0u;
        LED_OFF();
        Cmd_Reply("LED OFF\r\n");
        break;
    case '3':
        s_beep_enable = 1u;
        s_beep_level  = 1u;
        s_beep_tick   = s_ms_ticks;
        BEEP_ON();                          /* 先立即响，节奏由 Process() 按 SysTick 维持 */
        Cmd_Reply("BEEP ON\r\n");
        break;
    case '4':
        s_beep_enable = 0u;
        BEEP_OFF();
        Cmd_Reply("BEEP OFF\r\n");
        break;
    case '0':
        s_led_enable  = 0u;
        s_beep_enable = 0u;
        LED_OFF();
        BEEP_OFF();
        Cmd_Reply("ALL OFF\r\n");
        break;
    default:
        break;                              /* 其它字符（含 \r \n）忽略 */
    }
}

/* ------------------------------ 对外接口 ---------------------------------- */
uint32_t UsartCmd_GetTick(void)
{
    return s_ms_ticks;
}

void UsartCmd_Init(void)
{
    /* 1. 开时钟：GPIOA + GPIOB + USART1 */
    RCC_APB2ENR |= RCC_IOPAEN | RCC_IOPBEN | RCC_USART1EN;

    /* 2. 配 GPIOA_CRH（pin8~15，每脚 4 位）：
     *    PA8  -> bits[3:0]   推挽输出 50MHz = 0x3（BEEP）
     *    PA9  -> bits[7:4]   复用推挽      = 0xB（USART1_TX）
     *    PA10 -> bits[11:8]  上拉输入      = 0x8（USART1_RX）
     * 一次性清掉这 12 位，不碰其它引脚。 */
    GPIOA_CRH &= ~(0xFFFUL << 0);
    GPIOA_CRH |=  (0x3UL << 0) | (0xBUL << 4) | (0x8UL << 8);
    GPIOA_ODR |=  (1UL << 10);          /* ODR=1 选上拉 */

    /* 3. 配 GPIOB_CRL：PB0/PB1/PB5 推挽输出 50MHz = 0x3
     *    PB0 -> bits[3:0]，PB1 -> bits[7:4]，PB5 -> bits[23:20] */
    GPIOB_CRL &= ~(0xFFUL << 0);
    GPIOB_CRL |=  (0x33UL << 0);
    GPIOB_CRL &= ~(0xFUL << 20);
    GPIOB_CRL |=  (0x3UL << 20);

    /* 4. 上电全灭（共阳 LED 输出高，PNP 蜂鸣器输出高） */
    LED_OFF();
    BEEP_OFF();

    /* 5. 配 USART1：115200 8N1，无硬件流控，接收中断 */
    USART1_CR1 = 0UL;
    USART1_CR2 = 0UL;                   /* 1 停止位 */
    USART1_CR3 = 0UL;                   /* 无 RTS/CTS */
    USART1_BRR = (CMD_HCLK / CMD_BAUD); /* 625 */
    USART1_CR1 = CR1_RE | CR1_TE | CR1_RXNEIE | CR1_UE;
    NVIC_ISER1 = NVIC_ISER1_USART1;

    /* 6. 配 SysTick：1ms 中断时基（取代原来的 Delay_ms 空循环）
     *    LOAD = HCLK/1000 - 1 = 71999；CLKSOURCE=1 用 HCLK 而非 HCLK/8。
     *    SysTick 属内核异常，不用配 NVIC_ISER，TICKINT 位即可开中断。 */
    SYSTICK_CTRL = 0UL;
    SYSTICK_LOAD = (CMD_HCLK / CMD_SYSTICK_HZ) - 1UL;
    SYSTICK_VAL  = 0UL;
    SYSTICK_CTRL = SYSTICK_ENABLE | SYSTICK_TICKINT | SYSTICK_CLKSOURCE;

#if CMD_BANNER
    Cmd_Reply("SysTick 1ms + USART1 CMD Ready\r\n");
    Cmd_DelayMs(10);                    /* 演示：这个延时由 SysTick 驱动，不是空循环 */
    Cmd_Reply("1:LED ON 2:LED OFF 3:BEEP ON 4:BEEP OFF 0:ALL OFF (100ms)\r\n");
#endif
}

void UsartCmd_Process(void)
{
    uint8_t ch;

    /* 取出中断收到的所有命令字符 */
    while (s_cmd_tail != s_cmd_head) {
        ch = s_cmd_buf[s_cmd_tail];
        s_cmd_tail = (uint8_t)((s_cmd_tail + 1u) & CMD_RX_MASK);
        Cmd_Execute(ch);
    }

    /* 灯和蜂鸣器的 100ms 节拍都在这里由 SysTick 时基驱动，主循环不阻塞 */
#if CMD_LED_PULSE
    Cmd_LedPulsed();
#endif
#if CMD_BEEP_PULSE
    Cmd_BeepPulsed();
#endif

    /* 兜底：只要处于"停"状态，无条件把灯和蜂鸣器拉回静音电平。
     * 这样即使节拍因任何原因没翻转，也不会卡在"一直响/一直亮"。 */
    if (s_beep_enable == 0u) {
        BEEP_OFF();
    }
    if (s_led_enable == 0u) {
        LED_OFF();
    }
}

/* --------------------------- 中断服务函数 --------------------------------- */
void SysTick_Handler(void)
{
    (void)SYSTICK_CTRL;                 /* 读 CTRL 清 COUNTFLAG */
    s_ms_ticks++;
}

void USART1_IRQHandler(void)
{
    uint8_t ch;
    uint8_t next;

    /* 读 SR 再读 DR 的顺序同时清掉 RXNE / ORE 等错误标志 */
    if ((USART1_SR & SR_RXNE) != 0UL) {
        ch = (uint8_t)(USART1_DR & 0xFFUL);
        next = (uint8_t)((s_cmd_head + 1u) & CMD_RX_MASK);
        if (next != s_cmd_tail) {       /* 队列满则丢弃，不阻塞中断 */
            s_cmd_buf[s_cmd_head] = ch;
            s_cmd_head = next;
        }
    }
}

/* ------------------------------ 程序入口 ---------------------------------- */
int main(void)
{
    UsartCmd_Init();

    while (1) {
        UsartCmd_Process();   /* 非阻塞：命令、灯与蜂鸣器的 100ms 节拍都靠 SysTick 时基 */
    }
}

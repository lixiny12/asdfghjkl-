/**
 * ************************************************************************
 * bsp_rtos_module.c —— FreeRTOS_Module 模块：把之前一系列功能搬上 FreeRTOS
 * ---------------------------------------------------------------------------
 * 【全新独立模块 RTOS_Module/ ：原有 main.c、bsp_*.c、app_main*.c、*_all_in_one.c 全部不动】
 * 【模块自包含：bsp_rtos_module.c(代码+main) + bsp_rtos_module.h + FreeRTOSConfig.h】
 * 【工程里只需让 bsp_rtos_module.c 这一个 .c 参与编译，自带 main()】
 *
 * 任务创建采用教材写法：main 只建启动任务 AppTaskCreate（优先级1、栈512），
 * 它在临界区里创建下面 5 个任务后 vTaskDelete 自删，再启动调度器。
 *
 * 把之前做过的每个功能变成一个 FreeRTOS 任务（Task）：
 *   vTaskCmd    优先级3  串口/按键命令队列分发，控制 LED 与蜂鸣器并使能 100ms 节拍
 *   vTaskKey    优先级3  20ms 扫描 KEY1(PA0)/KEY2(PC13)，按下往命令队列投递
 *   vTaskLed    优先级2  LED 100ms 节拍（可切七色循环）
 *   vTaskBeep   优先级2  蜂鸣器 100ms 节拍
 *   vTaskDHT11  优先级2  每 2s 读 DHT11，温湿度经串口上报上位机
 * 任务间通信：g_qCmd 命令队列（USART1 中断里用 xQueueSendFromISR，
 *             KEY 任务里用 xQueueSend）；g_txMutex 保护 USART1 发送，避免多任务抢串口。
 * 阻塞全部用 vTaskDelay / vTaskDelayUntil，不再有任何空循环等待。
 *
 * 【时钟的变化】FreeRTOS 接管 SysTick 作为 1ms 内核 tick（xPortSysTickHandler），
 *   所以不能再自己定义 SysTick_Handler，也不能再用 SysTick->VAL 拼微秒时基。
 *   本模板改用 TIM2 自由运行计数器：72MHz/(71+1)=1MHz，CNT 每 us 加 1
 *   （TIM2 是 16 位，65.536ms 回绕，微秒间隔统一用 16 位模差值计算），
 *   给 DHT11 的 20ms 起始信号、40us 位采样点、超时判定提供硬件时基，
 *   不受任务切换和临界区影响。DHT11 读时序期间用 taskENTER_CRITICAL() 保护。
 *
 * 硬件依据（奥松 DHT11 说明书 + 野火指南者原理图）：
 *   USART1 PA9(TX)/PA10(RX) 经 CH340G，115200 8N1
 *   RGB LED 共阳低电平亮：PB5 红 / PB0 绿 / PB1 蓝
 *   BEEP = PA8，实测高电平响、低电平停
 *   KEY1 = PA0（按下高电平，下拉输入）、KEY2 = PC13（按下低电平，上拉输入）
 *   DHT11 U16 接口 DATA = PE6，板上 3V3 与 2.7K 上拉
 *   DHT11：起始拉低 18~30ms；响应 83us 低 + 87us 高；
 *          位 50~58us 低 + '0' 23~27us 高 / '1' 68~74us 高；40bit 高位先传；
 *          校验和 = 前四字节和低 8 位；采样间隔 >=2s
 *
 * 依赖：FreeRTOS V9.0.0 内核（tasks.c/queue.c/list.c/port.c/heap_4.c，工程 FreeRTOS 组）、
 *       本模块目录内的 FreeRTOSConfig.h。纯寄存器外设操作，不加标准外设库文件。
 * ************************************************************************
 */

#include <stdint.h>
#include "bsp_rtos_module.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

/* --------------------------- 可改的参数 ----------------------------------- */
#define FRT_HCLK             72000000UL
#define FRT_BAUD             115200UL
#define FRT_LED_PERIOD_MS    100UL         /* LED 节拍 */
#define FRT_BEEP_PERIOD_MS   100UL         /* 蜂鸣器节拍 */
#define FRT_KEY_PERIOD_MS    20UL          /* 按键扫描 */
#define FRT_DHT_PERIOD_MS    2000UL        /* DHT11 上报周期，说明书要求 >=2s */
#define FRT_DHT_INIT_MS      2000UL        /* 上电等 DHT11 初始化 */
#define FRT_DHT_START_MS     20UL          /* 起始信号 18~30ms */
#define FRT_DHT_SAMPLE_US    40UL          /* 位采样点 */
#define FRT_DHT_RESP_TIMEOUT 200UL
#define FRT_DHT_BIT_TIMEOUT  100UL
#define FRT_SEVEN_COLOR      0u            /* 0=100ms 白光闪；1=七色循环 */
#define FRT_BANNER           1u
#define BEEP_ACTIVE_LOW      0u            /* 板子实测：高电平响、低电平停 */

/* --------------------------- 寄存器地址 ----------------------------------- */
#define RCC_BASE             0x40021000UL
#define GPIOA_BASE           0x40010800UL
#define GPIOB_BASE           0x40010C00UL
#define GPIOC_BASE           0x40011000UL
#define GPIOE_BASE           0x40011800UL
#define USART1_BASE          0x40013800UL
#define TIM2_BASE            0x40000000UL
#define NVIC_BASE            0xE000E000UL

#define RCC_APB2ENR          (*(volatile uint32_t *)(RCC_BASE    + 0x18UL))
#define RCC_APB1ENR          (*(volatile uint32_t *)(RCC_BASE    + 0x1CUL))

#define GPIOA_CRL            (*(volatile uint32_t *)(GPIOA_BASE  + 0x00UL))
#define GPIOA_CRH            (*(volatile uint32_t *)(GPIOA_BASE  + 0x04UL))
#define GPIOA_IDR            (*(volatile uint32_t *)(GPIOA_BASE  + 0x08UL))
#define GPIOA_ODR            (*(volatile uint32_t *)(GPIOA_BASE  + 0x0CUL))
#define GPIOA_BSRR           (*(volatile uint32_t *)(GPIOA_BASE  + 0x10UL))
#define GPIOB_CRL            (*(volatile uint32_t *)(GPIOB_BASE  + 0x00UL))
#define GPIOB_BSRR           (*(volatile uint32_t *)(GPIOB_BASE  + 0x10UL))
#define GPIOC_CRH            (*(volatile uint32_t *)(GPIOC_BASE  + 0x04UL))
#define GPIOC_IDR            (*(volatile uint32_t *)(GPIOC_BASE  + 0x08UL))
#define GPIOC_ODR            (*(volatile uint32_t *)(GPIOC_BASE  + 0x0CUL))
#define GPIOE_CRL            (*(volatile uint32_t *)(GPIOE_BASE  + 0x00UL))
#define GPIOE_IDR            (*(volatile uint32_t *)(GPIOE_BASE  + 0x08UL))
#define GPIOE_ODR            (*(volatile uint32_t *)(GPIOE_BASE  + 0x0CUL))
#define GPIOE_BSRR           (*(volatile uint32_t *)(GPIOE_BASE  + 0x10UL))

#define USART1_SR            (*(volatile uint32_t *)(USART1_BASE + 0x00UL))
#define USART1_DR            (*(volatile uint32_t *)(USART1_BASE + 0x04UL))
#define USART1_BRR           (*(volatile uint32_t *)(USART1_BASE + 0x08UL))
#define USART1_CR1           (*(volatile uint32_t *)(USART1_BASE + 0x0CUL))
#define USART1_CR2           (*(volatile uint32_t *)(USART1_BASE + 0x10UL))
#define USART1_CR3           (*(volatile uint32_t *)(USART1_BASE + 0x14UL))

#define TIM2_CR1             (*(volatile uint32_t *)(TIM2_BASE   + 0x00UL))
#define TIM2_EGR             (*(volatile uint32_t *)(TIM2_BASE   + 0x14UL))
#define TIM2_CNT             (*(volatile uint32_t *)(TIM2_BASE   + 0x24UL))
#define TIM2_PSC             (*(volatile uint32_t *)(TIM2_BASE   + 0x28UL))
#define TIM2_ARR             (*(volatile uint32_t *)(TIM2_BASE   + 0x2CUL))

#define NVIC_ISER1           (*(volatile uint32_t *)(NVIC_BASE   + 0x104UL))
#define NVIC_IPR_USART1      (*(volatile uint8_t  *)(0xE000E400UL + 37UL))

/* ----------------------------- 位定义 ------------------------------------- */
#define RCC_IOPAEN           (1UL << 2)
#define RCC_IOPBEN           (1UL << 3)
#define RCC_IOPCEN           (1UL << 4)
#define RCC_IOPEEN           (1UL << 6)
#define RCC_USART1EN         (1UL << 14)
#define RCC_TIM2EN           (1UL << 0)

#define SR_RXNE              (1UL << 5)
#define SR_TXE               (1UL << 7)
#define CR1_RE               (1UL << 2)
#define CR1_TE               (1UL << 3)
#define CR1_RXNEIE           (1UL << 5)
#define CR1_UE               (1UL << 13)

#define USART1_IRQn          37u
#define NVIC_ISER1_USART1    (1UL << (USART1_IRQn - 32u))
#define USART1_IRQ_PRIO      (uint8_t)(15UL << 4)   /* 优先级15，允许 FromISR API */

/* LED 共阳：BSRR 高 16 位写 1 -> 输出低 -> 亮；低 16 位写 1 -> 输出高 -> 灭 */
#define LED_R_PIN            (1UL << 5)
#define LED_G_PIN            (1UL << 0)
#define LED_B_PIN            (1UL << 1)
#define LED_ALL              (LED_R_PIN | LED_G_PIN | LED_B_PIN)
#define LED_SET(on)          (GPIOB_BSRR = (((uint32_t)(on) << 16) | (LED_ALL & ~(uint32_t)(on))))
#define LED_ON()             LED_SET(LED_ALL)
#define LED_OFF()            LED_SET(0)

#define BEEP_PIN             (1UL << 8)
#if BEEP_ACTIVE_LOW
#define BEEP_ON()            (GPIOA_BSRR = (BEEP_PIN << 16))
#define BEEP_OFF()           (GPIOA_BSRR =  BEEP_PIN)
#else
#define BEEP_ON()            (GPIOA_BSRR =  BEEP_PIN)
#define BEEP_OFF()           (GPIOA_BSRR = (BEEP_PIN << 16))
#endif

#define KEY1_PIN             (1UL << 0)    /* PA0，按下为高 */
#define KEY2_PIN             (1UL << 13)   /* PC13，按下为低 */

#define DHT_PIN              (1UL << 6)    /* PE6 */
#define DHT_CRL_SHIFT        24u           /* PE6 在 GPIOE_CRL bits[27:24] */

/* ------------------------- RTOS 对象与共享状态 ---------------------------- */
/* 启动任务句柄：main 里创建 AppTaskCreate，它在临界区里建其余 5 个任务后自删 */
static TaskHandle_t      AppTaskCreate_Handle = NULL;
static QueueHandle_t     g_qCmd;
static SemaphoreHandle_t g_txMutex;

static volatile uint8_t  s_led_enable  = 0u;
static volatile uint8_t  s_led_level   = 0u;
static volatile uint8_t  s_beep_enable = 0u;
static volatile uint8_t  s_beep_level  = 0u;

#if FRT_SEVEN_COLOR
static const uint8_t s_color[7] = {
    (uint8_t)(LED_R_PIN),
    (uint8_t)(LED_G_PIN),
    (uint8_t)(LED_B_PIN),
    (uint8_t)(LED_R_PIN | LED_G_PIN),
    (uint8_t)(LED_G_PIN | LED_B_PIN),
    (uint8_t)(LED_R_PIN | LED_B_PIN),
    (uint8_t)(LED_ALL)
};
#endif

/* ------------------------------ 串口发送 ---------------------------------- */
static void Uart_SendByte(uint8_t ch)
{
    while ((USART1_SR & SR_TXE) == 0UL) { }
    USART1_DR = (uint32_t)ch;
}

static void Uart_SendStr(const char *str)
{
    while (*str != '\0') {
        Uart_SendByte((uint8_t)*str);
        str++;
    }
}

static void Uart_SendUint(uint32_t v)
{
    char buf[12];
    uint8_t n = 0u;
    uint8_t i;

    if (v == 0UL) {
        Uart_SendByte('0');
        return;
    }
    while (v > 0UL) {
        buf[n++] = (char)('0' + (v % 10UL));
        v /= 10UL;
    }
    for (i = n; i > 0u; i--) {
        Uart_SendByte((uint8_t)buf[i - 1u]);
    }
}

/* 定点小数：v 放大 10 倍(dp=1)或 100 倍(dp=2)，可带负号 */
static void Uart_SendFixed(int32_t v, uint8_t dp)
{
    uint32_t div;
    uint32_t a;

    div = (dp == 2u) ? 100u : 10u;
    if (v < 0) {
        Uart_SendByte('-');
        a = (uint32_t)(-v);
    } else {
        a = (uint32_t)v;
    }
    Uart_SendUint(a / div);
    Uart_SendByte('.');
    if (dp == 2u) {
        Uart_SendByte((uint8_t)('0' + (a % 100u) / 10u));
        Uart_SendByte((uint8_t)('0' + (a % 10u)));
    } else {
        Uart_SendByte((uint8_t)('0' + (a % 10u)));
    }
}

/* 一行完整输出用 Begin/End 包住，互斥量防止多任务交叉打印 */
static void Uart_Begin(void)
{
    xSemaphoreTake(g_txMutex, portMAX_DELAY);
}

static void Uart_End(void)
{
    xSemaphoreGive(g_txMutex);
}

/* --------------------- 微秒时基（TIM2 硬件计数器） ------------------------
 * 注意：STM32F1 的 TIM2 是 16 位计数器（stm32f10x.h 的 TIM_TypeDef.CNT /
 * ARR 均为 uint16_t），1MHz 下每 65536us(65.536ms) 回绕一次，不是 32 位。
 * 一次 DHT11 读约 24ms，约有 1/3 概率跨过回绕点；若直接做 32 位减法，
 * now < t0 时会得到约 42.9 亿的巨大差值，使 20ms 起始信号被提前结束、
 * 超时判断立即失败，表现为频繁 "DHT11 ERR 1~4"、温湿度时有时无。
 * 因此所有间隔一律用 16 位无符号差值（模 65536）计算，回绕自动正确；
 * 本工程最长等待为 20000us，远小于 65536us，安全。
 */
static uint32_t Dht_NowUs(void)
{
    return (uint32_t)(TIM2_CNT & 0xFFFFUL);   /* 1MHz，16 位 */
}

static uint32_t Dht_ElapsedUs(uint32_t t0)
{
    return (uint32_t)(uint16_t)(Dht_NowUs() - t0);
}

static void Dht_DelayUs(uint32_t us)
{
    uint32_t t0 = Dht_NowUs();
    while (Dht_ElapsedUs(t0) < us) { }
}

static uint8_t Dht_WaitLevel(uint8_t high, uint32_t timeout_us)
{
    uint32_t t0 = Dht_NowUs();

    while (Dht_ElapsedUs(t0) < timeout_us) {
        uint8_t now = (GPIOE_IDR & DHT_PIN) ? 1u : 0u;
        if (now == high) {
            return 1u;
        }
    }
    return 0u;
}

/* --------------------------- DHT11 单总线 --------------------------------- */
static void Dht_ModeOutput(void)
{
    GPIOE_CRL &= ~(0xFUL << DHT_CRL_SHIFT);
    GPIOE_CRL |=  (0x3UL << DHT_CRL_SHIFT);   /* 推挽输出 50MHz */
}

static void Dht_ModeInputPullUp(void)
{
    GPIOE_CRL &= ~(0xFUL << DHT_CRL_SHIFT);
    GPIOE_CRL |=  (0x8UL << DHT_CRL_SHIFT);   /* 上/下拉输入 */
    GPIOE_ODR |= DHT_PIN;                     /* 上拉 */
}

/* 返回 0 成功；1 无响应低 / 2 无响应高 / 3 起始位超时 / 4 位超时 / 5 校验错 */
static uint8_t Dht_Read(uint8_t *data)
{
    uint8_t i, j, bit, byte, sum;

    Dht_ModeOutput();
    GPIOE_BSRR = (DHT_PIN << 16);              /* 输出低 */
    Dht_DelayUs(FRT_DHT_START_MS * 1000UL);
    Dht_ModeInputPullUp();                     /* 释放总线 */

    if (Dht_WaitLevel(0u, FRT_DHT_RESP_TIMEOUT) == 0u) return 1u;
    if (Dht_WaitLevel(1u, FRT_DHT_RESP_TIMEOUT) == 0u) return 2u;
    if (Dht_WaitLevel(0u, FRT_DHT_RESP_TIMEOUT) == 0u) return 3u;

    for (i = 0u; i < 5u; i++) {
        byte = 0u;
        for (j = 0u; j < 8u; j++) {
            if (Dht_WaitLevel(1u, FRT_DHT_BIT_TIMEOUT) == 0u) return 4u;
            Dht_DelayUs(FRT_DHT_SAMPLE_US);
            bit = (GPIOE_IDR & DHT_PIN) ? 1u : 0u;
            byte = (uint8_t)((byte << 1) | bit);
            if ((i != 4u) || (j != 7u)) {
                if (Dht_WaitLevel(0u, FRT_DHT_BIT_TIMEOUT) == 0u) return 4u;
            }
        }
        data[i] = byte;
    }

    sum = (uint8_t)(data[0] + data[1] + data[2] + data[3]);
    if (sum != data[4]) {
        return 5u;
    }
    return 0u;
}

static void Dht_Report(const uint8_t *d)
{
    int32_t humi10;
    int32_t temp100;
    uint8_t sign;
    uint8_t tdec;

    humi10  = (int32_t)(d[0] * 10u + d[1]);
    sign    = (uint8_t)((d[3] & 0x80u) != 0u);
    tdec    = (uint8_t)(d[3] & 0x7Fu);
    temp100 = (int32_t)(d[2] * 100u + tdec);
    if (sign != 0u) {
        temp100 = -temp100;
    }

    Uart_Begin();
    Uart_SendStr("Humi: ");
    Uart_SendFixed(humi10, 1u);
    Uart_SendStr(" %RH   Temp: ");
    Uart_SendFixed(temp100, 2u);
    Uart_SendStr(" C\r\n");
    Uart_End();
}

/* ------------------------------ 板级初始化 -------------------------------- */
static void Board_Init(void)
{
    /* 1. 时钟：GPIOA/B/C/E + USART1 + TIM2 */
    RCC_APB2ENR |= RCC_IOPAEN | RCC_IOPBEN | RCC_IOPCEN | RCC_IOPEEN | RCC_USART1EN;
    RCC_APB1ENR |= RCC_TIM2EN;

    /* 2. GPIOA：PA8 推挽(BEEP)=0x3，PA9 复用推挽(TX)=0xB，PA10 上拉输入(RX)=0x8 */
    GPIOA_CRH &= ~(0xFFFUL << 0);
    GPIOA_CRH |=  (0x3UL << 0) | (0xBUL << 4) | (0x8UL << 8);
    GPIOA_ODR |=  (1UL << 10);

    /* 3. KEY1=PA0 下拉输入；KEY2=PC13 上拉输入 */
    GPIOA_CRL &= ~(0xFUL << 0);
    GPIOA_CRL |=  (0x8UL << 0);
    GPIOA_ODR &= ~KEY1_PIN;
    GPIOC_CRH &= ~(0xFUL << 20);
    GPIOC_CRH |=  (0x8UL << 20);
    GPIOC_ODR |=  KEY2_PIN;

    /* 4. RGB LED：PB0/PB1/PB5 推挽输出 */
    GPIOB_CRL &= ~(0xFFUL << 0);
    GPIOB_CRL |=  (0x33UL << 0);
    GPIOB_CRL &= ~(0xFUL << 20);
    GPIOB_CRL |=  (0x3UL << 20);

    /* 5. 上电全灭；DHT11 总线空闲高 */
    LED_OFF();
    BEEP_OFF();
    Dht_ModeInputPullUp();

    /* 6. USART1：115200 8N1，先不使能接收中断 */
    USART1_CR1 = 0UL;
    USART1_CR2 = 0UL;
    USART1_CR3 = 0UL;
    USART1_BRR = (FRT_HCLK / FRT_BAUD);        /* 625 */
    USART1_CR1 = CR1_RE | CR1_TE | CR1_UE;

    /* 7. TIM2：72MHz/72=1MHz，CNT 每 us 加 1（FreeRTOS 已占用 SysTick）
     *    TIM2 为 16 位计数器，ARR 满量程 0xFFFF，65.536ms 回绕一次；
     *    微秒时基用 16 位模差值计算，回绕不影响 DHT11 时序。 */
    TIM2_CR1 = 0UL;
    TIM2_PSC = 71UL;
    TIM2_ARR = 0xFFFFUL;
    TIM2_EGR = 1UL;                            /* 产生更新事件装载 PSC */
    TIM2_CR1 = 1UL;                            /* CEN */

#if FRT_BANNER
    /* 调度器尚未启动，此时无并发，直接发即可，不用互斥量 */
    Uart_SendStr("FreeRTOS V9.0.0 + STM32F103 Ready (115200 8N1)\r\n");
    Uart_SendStr("Cmd: 1 LED ON / 2 LED OFF / 3 BEEP ON / 4 BEEP OFF / 0 ALL OFF\r\n");
    Uart_SendStr("KEY1->'1'  KEY2->'3'  DHT11 every 2s\r\n");
#endif
}

/* 队列建好之后再开中断，避免中断里用到空句柄 */
static void Usart_StartReceive(void)
{
    NVIC_IPR_USART1 = USART1_IRQ_PRIO;
    NVIC_ISER1      = NVIC_ISER1_USART1;
    USART1_CR1     |= CR1_RXNEIE;
}

/* ------------------------------ FreeRTOS 任务 ----------------------------- */
static void vTaskCmd(void *pvParameters)
{
    uint8_t ch;

    (void)pvParameters;
    for (;;) {
        if (xQueueReceive(g_qCmd, &ch, portMAX_DELAY) == pdTRUE) {
            switch (ch) {
            case '1':
                s_led_enable = 1u;
                s_led_level  = 1u;
                LED_ON();
                Uart_Begin(); Uart_SendStr("LED ON\r\n"); Uart_End();
                break;
            case '2':
                s_led_enable = 0u;
                LED_OFF();
                Uart_Begin(); Uart_SendStr("LED OFF\r\n"); Uart_End();
                break;
            case '3':
                s_beep_enable = 1u;
                s_beep_level  = 1u;
                BEEP_ON();
                Uart_Begin(); Uart_SendStr("BEEP ON\r\n"); Uart_End();
                break;
            case '4':
                s_beep_enable = 0u;
                BEEP_OFF();
                Uart_Begin(); Uart_SendStr("BEEP OFF\r\n"); Uart_End();
                break;
            case '0':
                s_led_enable  = 0u;
                s_beep_enable = 0u;
                LED_OFF();
                BEEP_OFF();
                Uart_Begin(); Uart_SendStr("ALL OFF\r\n"); Uart_End();
                break;
            default:
                break;                       /* 含 \r \n，忽略 */
            }
        }
    }
}

static void vTaskKey(void *pvParameters)
{
    uint8_t last1 = 0u, last2 = 0u, k1, k2;
    uint8_t cmd;

    (void)pvParameters;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(FRT_KEY_PERIOD_MS));
        k1 = (GPIOA_IDR & KEY1_PIN) ? 1u : 0u;         /* KEY1 高电平有效 */
        k2 = (GPIOC_IDR & KEY2_PIN) ? 0u : 1u;         /* KEY2 低电平有效 */
        if ((k1 != 0u) && (last1 == 0u)) {
            cmd = '1';
            xQueueSend(g_qCmd, &cmd, 0);
        }
        if ((k2 != 0u) && (last2 == 0u)) {
            cmd = '3';
            xQueueSend(g_qCmd, &cmd, 0);
        }
        last1 = k1;
        last2 = k2;
    }
}

static void vTaskLed(void *pvParameters)
{
    TickType_t xLastWake;
#if FRT_SEVEN_COLOR
    uint8_t idx = 0u;
#endif

    (void)pvParameters;
    xLastWake = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(FRT_LED_PERIOD_MS));
#if FRT_SEVEN_COLOR
        if (s_led_enable != 0u) {
            LED_SET(s_color[idx]);
            idx = (uint8_t)((idx + 1u) % 7u);
        } else {
            LED_OFF();
        }
#else
        if (s_led_enable != 0u) {
            s_led_level = (uint8_t)(s_led_level == 0u);
            if (s_led_level != 0u) {
                LED_ON();
            } else {
                LED_OFF();
            }
        } else {
            LED_OFF();
        }
#endif
    }
}

static void vTaskBeep(void *pvParameters)
{
    TickType_t xLastWake;

    (void)pvParameters;
    xLastWake = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(FRT_BEEP_PERIOD_MS));
        if (s_beep_enable != 0u) {
            s_beep_level = (uint8_t)(s_beep_level == 0u);
            if (s_beep_level != 0u) {
                BEEP_ON();
            } else {
                BEEP_OFF();
            }
        } else {
            BEEP_OFF();
        }
    }
}

static void vTaskDHT11(void *pvParameters)
{
    uint8_t data[5];
    uint8_t rc;
    TickType_t xLastWake;

    (void)pvParameters;
    vTaskDelay(pdMS_TO_TICKS(FRT_DHT_INIT_MS));      /* 上电等 2s */
    xLastWake = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(FRT_DHT_PERIOD_MS));

        /* 单总线时序不能被任务切换打断；TIM2 是硬件计数，临界区里照样走 */
        taskENTER_CRITICAL();
        rc = Dht_Read(data);
        taskEXIT_CRITICAL();

        if (rc == 0u) {
            Dht_Report(data);
        } else {
            Uart_Begin();
            Uart_SendStr("DHT11 ERR ");
            Uart_SendUint((uint32_t)rc);
            Uart_SendStr("\r\n");
            Uart_End();
        }
    }
}

/* --------------------------- 启动任务（教材写法） -------------------------- */
/**
 * AppTaskCreate：在临界区里创建其余 5 个任务，然后自删。
 * 临界区保证 5 个任务全部建好之前不会被调度打断；
 * 先退出临界区再删自己，避免带临界区删除任务导致中断状态残留。
 */
static void AppTaskCreate(void *pvParameters)
{
    (void)pvParameters;

    taskENTER_CRITICAL();                 /* 进入临界区 */

    xTaskCreate(vTaskCmd,   "Cmd",   128, NULL, 3, NULL);
    xTaskCreate(vTaskKey,   "Key",   128, NULL, 3, NULL);
    xTaskCreate(vTaskLed,   "Led",   128, NULL, 2, NULL);
    xTaskCreate(vTaskBeep,  "Beep",  128, NULL, 2, NULL);
    xTaskCreate(vTaskDHT11, "DHT11", 256, NULL, 2, NULL);

    taskEXIT_CRITICAL();                  /* 退出临界区 */

    vTaskDelete(AppTaskCreate_Handle);    /* 自删，此后本任务不再返回 */
    for (;;) { }
}

/* ------------------------------ 程序入口 ---------------------------------- */
int main(void)
{
    BaseType_t xReturn = pdFAIL;

    Board_Init();

    g_qCmd    = xQueueCreate(16u, sizeof(uint8_t));
    g_txMutex = xSemaphoreCreateMutex();
    if ((g_qCmd == NULL) || (g_txMutex == NULL)) {
        Uart_SendStr("RTOS object create failed\r\n");
        while (1) { }
    }

    /* 建启动任务：它在临界区里创建其余 5 个任务，然后自删 */
    xReturn = xTaskCreate((TaskFunction_t)AppTaskCreate,
                          (const char *)"AppTaskCreate",
                          (uint16_t)512,
                          (void *)NULL,
                          (UBaseType_t)1,
                          (TaskHandle_t *)&AppTaskCreate_Handle);

    if (xReturn == pdPASS) {
        Usart_StartReceive();     /* 队列已建好，才允许 USART1 中断投递命令 */
        vTaskStartScheduler();    /* 启动调度器 */
    } else {
        Uart_SendStr("AppTaskCreate failed\r\n");
    }

    /* 调度器启动失败（一般是堆不够）才会走到这里 */
    Uart_SendStr("Scheduler failed to start\r\n");
    while (1) { }
}

/* --------------------------- 中断服务函数 --------------------------------- */
void USART1_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    uint8_t ch;

    if ((USART1_SR & SR_RXNE) != 0UL) {
        ch = (uint8_t)(USART1_DR & 0xFFUL);
        xQueueSendFromISR(g_qCmd, &ch, &xHigherPriorityTaskWoken);
    }
    portEND_SWITCHING_ISR(xHigherPriorityTaskWoken);
}

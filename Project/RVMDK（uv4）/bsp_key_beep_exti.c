/**
 * ************************************************************************
 * bsp_key_beep_exti.c —— 外部中断(EXTI)版：KEY1 控七色灯 / KEY2 控蜂鸣器 模块
 * ---------------------------------------------------------------------------
 * 【这是一个全新的独立模块，原来的 bsp_key_beep.c 保持不动、互不影响】
 *   新模块接口：KeyBeepExti_Init() / KeyBeepExti_Process()
 *   原模块接口：KeyBeep_Init()     / KeyBeep_Process()
 *   两者函数名不同，可同时存在于工程中而不会冲突（但同一时刻只调用其中一套）。
 *
 * 野火指南者 STM32F103VET6：
 *   KEY1  = PA0  -> EXTI0        按下高电平（上升沿触发）
 *   KEY2  = PC13 -> EXTI13       按下低电平（双边沿：按下/松开都进中断）
 *                【注意】两个按键电路相反！野火官方 bsp_exti.c 中
 *                KEY1 配 EXTI_Trigger_Rising，KEY2 配 EXTI_Trigger_Falling。
 *   BEEP  = PA8   高电平响（PA8 -> R19 1K -> Q4 基极）
 *   RGB   = PB5(红/TIM3_CH2 部分重映射), PB0(绿/CH3), PB1(蓝/CH4)
 *           共阳接 3V3，低电平点亮
 *
 * 中断方式 vs 轮询方式：
 *   轮询版：KeyBeep_Process() 每 20ms 去读一次按键电平。
 *   中断版：按键电平跳变时硬件自动进中断服务函数，只做"清标志 + 置事件标志"，
 *           KeyBeepExti_Process() 再根据事件做耗时的点灯/蜂鸣动作。响应更快。
 *
 * 纯寄存器实现，不调用任何 STM32 库函数，也不需要 stm32f10x.h。
 * 中断服务函数名 EXTI0_IRQHandler / EXTI15_10_IRQHandler 必须与启动文件向量表一致。
 * ************************************************************************
 */

#include <stdint.h>
#include "bsp_key_beep_exti.h"

/* ----------------------------- 寄存器地址 --------------------------------- */
#define RCC_BASE          0x40021000UL
#define AFIO_BASE         0x40010000UL
#define EXTI_BASE         0x40010400UL
#define GPIOA_BASE        0x40010800UL
#define GPIOB_BASE        0x40010C00UL
#define GPIOC_BASE        0x40011000UL
#define TIM3_BASE         0x40000400UL
#define NVIC_BASE         0xE000E000UL

#define RCC_APB2ENR       (*(volatile uint32_t *)(RCC_BASE   + 0x18UL))
#define RCC_APB1ENR       (*(volatile uint32_t *)(RCC_BASE   + 0x1CUL))
#define AFIO_MAPR         (*(volatile uint32_t *)(AFIO_BASE  + 0x04UL))
#define AFIO_EXTICR1      (*(volatile uint32_t *)(AFIO_BASE  + 0x08UL))  /* EXTI0~3   */
#define AFIO_EXTICR4      (*(volatile uint32_t *)(AFIO_BASE  + 0x14UL))  /* EXTI12~15 */

#define EXTI_IMR          (*(volatile uint32_t *)(EXTI_BASE  + 0x00UL))  /* 中断屏蔽   */
#define EXTI_RTSR         (*(volatile uint32_t *)(EXTI_BASE  + 0x08UL))  /* 上升沿触发 */
#define EXTI_FTSR         (*(volatile uint32_t *)(EXTI_BASE  + 0x0CUL))  /* 下降沿触发 */
#define EXTI_PR           (*(volatile uint32_t *)(EXTI_BASE  + 0x14UL))  /* 挂起标志(写1清零) */

#define GPIOA_CRL         (*(volatile uint32_t *)(GPIOA_BASE + 0x00UL))
#define GPIOA_CRH         (*(volatile uint32_t *)(GPIOA_BASE + 0x04UL))
#define GPIOA_IDR         (*(volatile uint32_t *)(GPIOA_BASE + 0x08UL))
#define GPIOA_ODR         (*(volatile uint32_t *)(GPIOA_BASE + 0x0CUL))
#define GPIOA_BSRR        (*(volatile uint32_t *)(GPIOA_BASE + 0x10UL))

#define GPIOB_CRL         (*(volatile uint32_t *)(GPIOB_BASE + 0x00UL))
#define GPIOC_CRH         (*(volatile uint32_t *)(GPIOC_BASE + 0x04UL))
#define GPIOC_IDR         (*(volatile uint32_t *)(GPIOC_BASE + 0x08UL))
#define GPIOC_ODR         (*(volatile uint32_t *)(GPIOC_BASE + 0x0CUL))

#define TIM3_CR1          (*(volatile uint32_t *)(TIM3_BASE  + 0x00UL))
#define TIM3_EGR          (*(volatile uint32_t *)(TIM3_BASE  + 0x14UL))
#define TIM3_CCMR1        (*(volatile uint32_t *)(TIM3_BASE  + 0x18UL))
#define TIM3_CCMR2        (*(volatile uint32_t *)(TIM3_BASE  + 0x1CUL))
#define TIM3_CCER         (*(volatile uint32_t *)(TIM3_BASE  + 0x20UL))
#define TIM3_PSC          (*(volatile uint32_t *)(TIM3_BASE  + 0x28UL))
#define TIM3_ARR          (*(volatile uint32_t *)(TIM3_BASE  + 0x2CUL))
#define TIM3_CCR2         (*(volatile uint32_t *)(TIM3_BASE  + 0x38UL))
#define TIM3_CCR3         (*(volatile uint32_t *)(TIM3_BASE  + 0x3CUL))
#define TIM3_CCR4         (*(volatile uint32_t *)(TIM3_BASE  + 0x40UL))

#define NVIC_ISER0        (*(volatile uint32_t *)(NVIC_BASE  + 0x100UL))  /* IRQ 0~31  */
#define NVIC_ISER1        (*(volatile uint32_t *)(NVIC_BASE  + 0x104UL))  /* IRQ 32~63 */

/* ------------------------------ 位定义 ------------------------------------ */
#define KEY1_PIN          (1UL << 0)    /* PA0 */
#define KEY2_PIN          (1UL << 13)   /* PC13 */
#define BEEP_PIN          (1UL << 8)    /* PA8 */

#define KEY1_READ()       ((GPIOA_IDR & KEY1_PIN)  ? 1u : 0u)
#define KEY2_READ()       ((GPIOC_IDR & KEY2_PIN)  ? 1u : 0u)

/* 两个按键的有效电平相反（野火官方 bsp_exti.c：KEY1 上升沿、KEY2 下降沿）：
 *   KEY1 按下 = 高电平（接 3V3，松开靠下拉）
 *   KEY2 按下 = 低电平（接 GND，松开靠上拉）
 * 若你的板子实测 KEY2 是"按下高电平"，把下面这个宏改成 1 即可适配。 */
#define KEY2_ACTIVE_LEVEL   0u
#define KEY2_IS_PRESSED()   ((KEY2_READ() == KEY2_ACTIVE_LEVEL) ? 1u : 0u)

/* 蜂鸣器：默认 PA8 高电平响。
 * 若你的板子是 PNP(S8550) 驱动、低电平才响，把 BEEP_ACTIVE_LOW 改成 1 即可，
 * 不需要手动对调下面两个宏。 */
#define BEEP_ACTIVE_LOW   1u

#if BEEP_ACTIVE_LOW
#define BEEP_ON()         (GPIOA_BSRR = (BEEP_PIN << 16))  /* 输出低 = 响 */
#define BEEP_OFF()        (GPIOA_BSRR =  BEEP_PIN)         /* 输出高 = 停 */
#else
#define BEEP_ON()         (GPIOA_BSRR =  BEEP_PIN)         /* 输出高 = 响 */
#define BEEP_OFF()        (GPIOA_BSRR = (BEEP_PIN << 16))  /* 输出低 = 停 */
#endif

/* ------------------------------ 节奏参数 ---------------------------------- */
#define COLOR_INTERVAL    200u    /* 每种颜色保持 200ms */
#define BEEP_HALF_PERIOD  100u    /* 蜂鸣器 100ms 响 / 100ms 停 */
#define KEY_DEBOUNCE_MS   20u     /* KEY1 按键消抖时间 */

/* ---------------- 中断与主循环之间传递的"事件标志"(必须 volatile) -------- */
static volatile uint8_t s_key1_event   = 0u;  /* KEY1 按下的事件 */
static volatile uint8_t s_key2_pressed = 0u;  /* KEY2 当前是否被按住 */

/* ------------------------------ 内部状态 ---------------------------------- */
static uint32_t s_tick           = 0UL;
static uint32_t s_led_tick       = 0UL;
static uint32_t s_beep_tick      = 0UL;
static uint32_t s_last_key1_time = 0UL;
static uint8_t  s_led_run        = 0u;   /* 0=灭灯, 1=七色循环 */
static uint8_t  s_color_idx      = 0u;
static uint8_t  s_beep_on        = 0u;

/* ------------------------------ 七色表 ------------------------------------ */
typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} Color_TypeDef;

static const Color_TypeDef COLOR_TABLE[7] = {
    { 255,   0,   0 },   /* 红   */
    { 255, 128,   0 },   /* 橙   */
    { 255, 255,   0 },   /* 黄   */
    {   0, 255,   0 },   /* 绿   */
    {   0, 255, 255 },   /* 青   */
    {   0,   0, 255 },   /* 蓝   */
    { 128,   0, 255 }    /* 紫   */
};

/* ------------------------------ 粗略延时 ---------------------------------- */
/**
 * @brief  空循环粗略延时，约 1ms/单位（72MHz 下）
 * @note   不依赖 SysTick / SystemCoreClock，时长随主频和优化等级变化。
 */
static void Delay_ms(uint32_t ms)
{
    volatile uint32_t i;
    while (ms--) {
        for (i = 0; i < 18000UL; i++) {
        }
    }
}

/* ------------------------------ 设置灯颜色 -------------------------------- */
static void SetColor(uint8_t r, uint8_t g, uint8_t b)
{
    TIM3_CCR2 = r;   /* 红 -> CH2 */
    TIM3_CCR3 = g;   /* 绿 -> CH3 */
    TIM3_CCR4 = b;   /* 蓝 -> CH4 */
}

/* ============== 中断服务函数：名字必须与启动文件向量表完全一致！============= */
/**
 * EXTI0 中断：PA0(KEY1) 上升沿触发
 * 中断里只做两件事：清标志 + 记事件，不做点灯/延时等耗时操作。
 */
void EXTI0_IRQHandler(void)
{
    if ((EXTI_PR & (1UL << 0)) != 0UL) {
        EXTI_PR = (1UL << 0);       /* 写 1 清挂起标志，不清会反复进中断 */
        s_key1_event = 1u;          /* 通知主循环：KEY1 被按下了 */
    }
}

/**
 * EXTI15_10 中断：PC13(KEY2) 双边沿触发（按下=下降沿、松开=上升沿）
 * 在中断里读当前电平，判断是按下还是松开。
 * 注意 KEY2 按下为低电平，不能直接把 IDR 电平当"按住"标志。
 */
void EXTI15_10_IRQHandler(void)
{
    if ((EXTI_PR & (1UL << 13)) != 0UL) {
        EXTI_PR = (1UL << 13);              /* 写 1 清挂起标志 */
        s_key2_pressed = KEY2_IS_PRESSED(); /* 低电平=按住，高电平=松开 */
    }
}

/* ------------------------------ GPIO/TIM3 初始化 -------------------------- */
static void Hardware_Init(void)
{
    /* 1. 时钟：AFIO(bit0), GPIOA(bit2), GPIOB(bit3), GPIOC(bit4), TIM3(APB1 bit1) */
    RCC_APB2ENR |= (1UL << 0) | (1UL << 2) | (1UL << 3) | (1UL << 4);
    RCC_APB1ENR |= (1UL << 1);

    /* 2. TIM3 部分重映射：CH2->PB5, CH3->PB0, CH4->PB1 */
    AFIO_MAPR &= ~(0x3UL << 10);
    AFIO_MAPR |=  (0x2UL << 10);

    /* 3. PA0：输入 + 内部下拉（按键按下接高电平）
     *    CNF=10, MODE=00 (0x8) 才是"上拉/下拉输入"；
     *    0x4 是浮空输入，ODR 下拉无效，引脚悬空会误触发 EXTI。 */
    GPIOA_CRL &= ~(0xFUL << (4UL * 0));
    GPIOA_CRL |=  (0x8UL << (4UL * 0));   /* CNF=10, MODE=00：上/下拉输入 */
    GPIOA_ODR &= ~KEY1_PIN;               /* ODR=0 -> 下拉（仅在 CNF=10 时生效） */

    /* 4. PA8：通用推挽输出 50MHz，初始关闭蜂鸣器 */
    GPIOA_CRH &= ~(0xFUL << 0);           /* PA8 在 CRH bit[3:0] */
    GPIOA_CRH |=  (0x3UL << 0);           /* CNF=00, MODE=11 */
    BEEP_OFF();                           /* 初始静音（低电平响的板子也不会上电误响） */

    /* 5. PC13：输入 + 内部上拉（KEY2 按下接 GND 为低电平，松开靠上拉拉高）
     *    CNF=10(0x8) 才是"上/下拉输入"，此时 ODR=1 选择上拉。
     *    这里绝不能配下拉：会与外部上拉形成分压，电平不确定、EXTI 反复误触发。 */
    GPIOC_CRH &= ~(0xFUL << (4UL * 5));   /* PC13 在 CRH bit[23:20] */
    GPIOC_CRH |=  (0x8UL << (4UL * 5));   /* CNF=10, MODE=00 */
    GPIOC_ODR |=  KEY2_PIN;               /* ODR=1 -> 上拉 */

    /* 6. PB0/PB1/PB5：复用推挽 50MHz，由 TIM3 控制 */
    GPIOB_CRL &= ~(0xFUL <<  0); GPIOB_CRL |= (0xBUL <<  0);  /* PB0 绿 */
    GPIOB_CRL &= ~(0xFUL <<  4); GPIOB_CRL |= (0xBUL <<  4);  /* PB1 蓝 */
    GPIOB_CRL &= ~(0xFUL << 20); GPIOB_CRL |= (0xBUL << 20);  /* PB5 红 */

    /* 7. TIM3 PWM：72MHz/(71+1)=1MHz，ARR=255 -> 约 3.9kHz */
    TIM3_CR1  = 0UL;
    TIM3_PSC  = 71UL;
    TIM3_ARR  = 255UL;
    TIM3_CCR2 = 0UL;
    TIM3_CCR3 = 0UL;
    TIM3_CCR4 = 0UL;

    TIM3_CCMR1 &= ~(0x7B00UL);
    TIM3_CCMR1 |=  (0x6800UL);            /* CH2: PWM1 + 预装载 */
    TIM3_CCMR2 &= ~(0x7B7BUL);
    TIM3_CCMR2 |=  (0x6868UL);            /* CH3/CH4: PWM1 + 预装载 */
    TIM3_CCER  &= ~(0x3330UL);
    TIM3_CCER  |=  (0x3330UL);            /* 使能 CH2/3/4，极性低（共阳灯） */
    TIM3_EGR = 0x01UL;
    TIM3_CR1 = (1UL << 7) | 1UL;          /* ARPE + CEN */
}

/* ------------------------------ EXTI/NVIC 初始化 -------------------------- */
static void EXTI_Init(void)
{
    /* 1) 选择中断源端口
     *    AFIO_EXTICR1[3:0] = 0000 -> EXTI0 来自 PA0
     *    AFIO_EXTICR4[7:4] = 0010 -> EXTI13 来自 PC13 (PC 编码 0x2) */
    AFIO_EXTICR1 &= ~(0xFUL << 0);
    AFIO_EXTICR1 |=  (0x0UL << 0);
    AFIO_EXTICR4 &= ~(0xFUL << 4);
    AFIO_EXTICR4 |=  (0x2UL << 4);

    /* 2) 触发方式：KEY1 按下为高电平 -> 上升沿；
     *              KEY2 按下为低电平 -> 下降沿（另外开上升沿，松开时能立刻停蜂鸣） */
    EXTI_RTSR |= (1UL << 0) | (1UL << 13);
    EXTI_FTSR |= (1UL << 13);

    /* 3) 先清残留标志再使能中断（避免上电误触发） */
    EXTI_PR = (1UL << 0) | (1UL << 13);
    EXTI_IMR |= (1UL << 0) | (1UL << 13);

    /* 4) NVIC 使能中断通道
     *    EXTI0_IRQn     = 6  -> ISER0 bit6
     *    EXTI15_10_IRQn = 40 -> ISER1 bit(40-32)=bit8 */
    NVIC_ISER0 |= (1UL << 6);
    NVIC_ISER1 |= (1UL << 8);
}

/* ------------------------------ 模块接口 ---------------------------------- */
void KeyBeepExti_Init(void)
{
    s_tick           = 0UL;
    s_led_tick       = 0UL;
    s_beep_tick      = 0UL;
    s_last_key1_time = 0UL;
    s_led_run        = 0u;
    s_color_idx      = 0u;
    s_beep_on        = 0u;
    s_key1_event     = 0u;
    s_key2_pressed   = 0u;

    Hardware_Init();
    EXTI_Init();
    SetColor(0, 0, 0);   /* 初始全灭 */
    BEEP_OFF();
}

void KeyBeepExti_Process(void)
{
    Delay_ms(1);         /* 约 1ms 一个 tick */
    s_tick++;

    /* --------- 处理 KEY1 中断事件：消抖后切换七色灯 --------- */
    if (s_key1_event != 0u) {
        s_key1_event = 0u;
        /* 距离上次处理超过消抖时间、且当前确实为按下，才算有效按键 */
        if (((uint32_t)(s_tick - s_last_key1_time) >= KEY_DEBOUNCE_MS) && (KEY1_READ() != 0u)) {
            s_last_key1_time = s_tick;
            s_led_run = (uint8_t)!s_led_run;
            s_color_idx = 0u;

            if (s_led_run) {
                SetColor(COLOR_TABLE[0].r, COLOR_TABLE[0].g, COLOR_TABLE[0].b);
                s_led_tick = s_tick;
            } else {
                SetColor(0, 0, 0);
            }
        }
    }

    /* --------- 七色灯循环：每 200ms 换一种颜色 --------- */
    if ((s_led_run != 0u) && ((uint32_t)(s_tick - s_led_tick) >= COLOR_INTERVAL)) {
        s_led_tick = s_tick;
        s_color_idx++;
        if (s_color_idx >= 7u) {
            s_color_idx = 0u;
        }
        SetColor(COLOR_TABLE[s_color_idx].r,
                 COLOR_TABLE[s_color_idx].g,
                 COLOR_TABLE[s_color_idx].b);
    }

    /* --------- 处理 KEY2 中断：按住就“滴滴”响，松开停止 --------- */
    if (s_key2_pressed != 0u) {
        if ((uint32_t)(s_tick - s_beep_tick) >= BEEP_HALF_PERIOD) {
            s_beep_tick = s_tick;
            s_beep_on = (uint8_t)!s_beep_on;
            if (s_beep_on) {
                BEEP_ON();
            } else {
                BEEP_OFF();
            }
        }
    } else {
        s_beep_on = 0u;
        BEEP_OFF();
    }
}

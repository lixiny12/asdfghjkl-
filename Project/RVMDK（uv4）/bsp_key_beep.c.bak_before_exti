/**
 * ************************************************************************
 * bsp_key_beep.c —— KEY1 控七色灯 / KEY2 控蜂鸣器 模块
 * ---------------------------------------------------------------------------
 * 野火指南者 STM32F103VET6：
 *   KEY1  = PA0   按下高电平
 *   KEY2  = PC13  按下高电平
 *   BEEP  = PA8   高电平响（PA8 -> R19 1K -> Q4 基极）
 *   RGB   = PB5(红/TIM3_CH2 部分重映射), PB0(绿/CH3), PB1(蓝/CH4)
 *           共阳接 3V3，低电平点亮
 *
 * 纯寄存器实现，不调用任何 STM32 库函数。
 ************************************************************************
 */

#include <stdint.h>
#include "bsp_key_beep.h"

/* ----------------------------- 寄存器地址 --------------------------------- */
#define RCC_BASE          0x40021000UL
#define AFIO_BASE         0x40010000UL
#define GPIOA_BASE        0x40010800UL
#define GPIOB_BASE        0x40010C00UL
#define GPIOC_BASE        0x40011000UL
#define TIM3_BASE         0x40000400UL

#define RCC_APB2ENR       (*(volatile uint32_t *)(RCC_BASE   + 0x18UL))
#define RCC_APB1ENR       (*(volatile uint32_t *)(RCC_BASE   + 0x1CUL))
#define AFIO_MAPR         (*(volatile uint32_t *)(AFIO_BASE  + 0x04UL))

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

/* ------------------------------ 位定义 ------------------------------------ */
#define KEY1_PIN          (1UL << 0)    /* PA0 */
#define KEY2_PIN          (1UL << 13)   /* PC13 */
#define BEEP_PIN          (1UL << 8)    /* PA8 */

#define KEY1_READ()       ((GPIOA_IDR & KEY1_PIN) ? 1u : 0u)
#define KEY2_READ()       ((GPIOC_IDR & KEY2_PIN) ? 1u : 0u)

/* 蜂鸣器：PA8 高电平响。若你的板子相反，把下面两个宏对调即可 */
#define BEEP_ON()         (GPIOA_BSRR =  BEEP_PIN)
#define BEEP_OFF()        (GPIOA_BSRR = (BEEP_PIN << 16))

/* ------------------------------ 节奏参数 ---------------------------------- */
#define COLOR_INTERVAL    200u    /* 每种颜色保持 200ms */
#define BEEP_HALF_PERIOD  100u    /* 蜂鸣器 100ms 响 / 100ms 停 */
#define KEY_SCAN_MS       20u     /* 按键扫描周期（软件消抖） */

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

/* ------------------------------ 内部状态 ---------------------------------- */
static uint32_t s_tick       = 0UL;
static uint32_t s_led_tick   = 0UL;
static uint32_t s_beep_tick  = 0UL;
static uint32_t s_key_tick   = 0UL;
static uint8_t  s_key1_last  = 0u;
static uint8_t  s_led_run    = 0u;   /* 0=灭灯, 1=七色循环 */
static uint8_t  s_color_idx  = 0u;
static uint8_t  s_beep_on    = 0u;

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

/* ------------------------------ 硬件初始化 -------------------------------- */
static void Hardware_Init(void)
{
    /* 1. 时钟：AFIO(bit0), GPIOA(bit2), GPIOB(bit3), GPIOC(bit4), TIM3(APB1 bit1) */
    RCC_APB2ENR |= (1UL << 0) | (1UL << 2) | (1UL << 3) | (1UL << 4);
    RCC_APB1ENR |= (1UL << 1);

    /* 2. TIM3 部分重映射：CH2->PB5, CH3->PB0, CH4->PB1 */
    AFIO_MAPR &= ~(0x3UL << 10);
    AFIO_MAPR |=  (0x2UL << 10);

    /* 3. PA0：输入 + 内部下拉（按键按下接高电平） */
    GPIOA_CRL &= ~(0xFUL << (4UL * 0));
    GPIOA_CRL |=  (0x4UL << (4UL * 0));   /* CNF=01, MODE=00 */
    GPIOA_ODR &= ~KEY1_PIN;               /* 下拉 */

    /* 4. PA8：通用推挽输出 50MHz，初始关闭蜂鸣器 */
    GPIOA_CRH &= ~(0xFUL << 0);           /* PA8 在 CRH bit[3:0] */
    GPIOA_CRH |=  (0x3UL << 0);           /* CNF=00, MODE=11 */
    GPIOA_ODR &= ~BEEP_PIN;

    /* 5. PC13：输入 + 内部下拉 */
    GPIOC_CRH &= ~(0xFUL << (4UL * 5));   /* PC13 在 CRH bit[23:20] */
    GPIOC_CRH |=  (0x4UL << (4UL * 5));
    GPIOC_ODR &= ~KEY2_PIN;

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

    TIM3_CCER &= ~(0x3330UL);
    TIM3_CCER |=  (0x3330UL);             /* 使能 CH2/3/4，极性低（共阳灯） */

    TIM3_EGR = 0x01UL;
    TIM3_CR1 = (1UL << 7) | 1UL;          /* ARPE + CEN */
}

/* ------------------------------ 模块接口 ---------------------------------- */
void KeyBeep_Init(void)
{
    s_tick = 0UL;
    s_led_tick = 0UL;
    s_beep_tick = 0UL;
    s_key_tick = 0UL;
    s_key1_last = 0u;
    s_led_run = 0u;
    s_color_idx = 0u;
    s_beep_on = 0u;

    Hardware_Init();
    SetColor(0, 0, 0);   /* 初始全灭 */
    BEEP_OFF();
}

void KeyBeep_Process(void)
{
    Delay_ms(1);         /* 约 1ms 一个 tick */
    s_tick++;

    /* --------- KEY1：每 20ms 扫描一次，检测“按下”边沿 --------- */
    if ((uint32_t)(s_tick - s_key_tick) >= KEY_SCAN_MS) {
        uint8_t k1;
        s_key_tick = s_tick;
        k1 = KEY1_READ();

        if ((k1 == 1u) && (s_key1_last == 0u)) {
            /* 按一下切换一次七色灯 */
            s_led_run = (uint8_t)!s_led_run;
            s_color_idx = 0u;

            if (s_led_run) {
                SetColor(COLOR_TABLE[0].r, COLOR_TABLE[0].g, COLOR_TABLE[0].b);
                s_led_tick = s_tick;
            } else {
                SetColor(0, 0, 0);
            }
        }
        s_key1_last = k1;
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

    /* --------- KEY2：按住就“滴滴”响，松开停止 --------- */
    if (KEY2_READ() != 0u) {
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

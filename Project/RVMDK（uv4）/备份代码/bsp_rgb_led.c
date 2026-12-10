#include "bsp_rgb_led.h"

/* 记录当前颜色，供 RGB_FadeTo() 使用 */
static uint8_t s_cur_r = 0;
static uint8_t s_cur_g = 0;
static uint8_t s_cur_b = 0;

/**
 * @brief  配置 RGB 灯用到的 GPIO
 * @note   PB5 是 TIM3_CH2，必须开启 AFIO 时钟并做部分重映射；
 *         PB0/PB1 本来就是 TIM3_CH3/CH4，无需重映射，但重映射会一起设置，不影响它们。
 */
static void RGB_GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RGB_GPIO_CLK, ENABLE);

    /* TIM3 部分重映射：CH1->PB4, CH2->PB5, CH3->PB0, CH4->PB1 */
    GPIO_PinRemapConfig(GPIO_PartialRemap_TIM3, ENABLE);

    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;     /* 复用推挽，由 TIM3 控制 */
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Pin   = RGB_RED_PIN;
    GPIO_Init(RGB_RED_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin   = RGB_GREEN_PIN;
    GPIO_Init(RGB_GREEN_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin   = RGB_BLUE_PIN;
    GPIO_Init(RGB_BLUE_PORT, &GPIO_InitStructure);
}

/**
 * @brief  配置 TIM3 输出 3 路 PWM
 * @note   ARR=255 -> 每路 256 级亮度。
 *         PSC=71  -> TIM3 时钟 72MHz/(71+1)=1MHz，PWM 频率约 1MHz/256 ≈ 3.9kHz，肉眼无闪烁。
 *         极性设为 Low：计数值小于 CCR 时输出低电平，灯点亮；CCR 越大越亮。
 */
static void RGB_TIM_Config(void)
{
    TIM_TimeBaseInitTypeDef  TIM_TimeBaseStructure;
    TIM_OCInitTypeDef        TIM_OCInitStructure;

    RCC_APB1PeriphClockCmd(RGB_TIM_CLK, ENABLE);

    TIM_TimeBaseStructure.TIM_Period        = 255;
    TIM_TimeBaseStructure.TIM_Prescaler     = 71;
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseStructure.TIM_CounterMode   = TIM_CounterMode_Up;
    TIM_TimeBaseInit(RGB_TIM, &TIM_TimeBaseStructure);

    TIM_OCStructInit(&TIM_OCInitStructure);   /* 先清零未用到的字段 */

    TIM_OCInitStructure.TIM_OCMode       = TIM_OCMode_PWM1;
    TIM_OCInitStructure.TIM_OutputState  = TIM_OutputState_Enable;
    TIM_OCInitStructure.TIM_Pulse        = 0;                  /* 初始全灭 */
    TIM_OCInitStructure.TIM_OCPolarity   = TIM_OCPolarity_Low; /* 低电平点亮（共阳） */

    /* 红：PB5 -> TIM3_CH2 */
    TIM_OC2Init(RGB_TIM, &TIM_OCInitStructure);
    TIM_OC2PreloadConfig(RGB_TIM, TIM_OCPreload_Enable);

    /* 绿：PB0 -> TIM3_CH3 */
    TIM_OC3Init(RGB_TIM, &TIM_OCInitStructure);
    TIM_OC3PreloadConfig(RGB_TIM, TIM_OCPreload_Enable);

    /* 蓝：PB1 -> TIM3_CH4 */
    TIM_OC4Init(RGB_TIM, &TIM_OCInitStructure);
    TIM_OC4PreloadConfig(RGB_TIM, TIM_OCPreload_Enable);

    TIM_ARRPreloadConfig(RGB_TIM, ENABLE);
    TIM_Cmd(RGB_TIM, ENABLE);
}

void RGB_LED_Init(void)
{
    /* 保证 SystemCoreClock 与实际主频一致，Delay_ms() 才能准确 */
    SystemCoreClockUpdate();

    RGB_GPIO_Config();
    RGB_TIM_Config();
    RGB_SetColor(0, 0, 0);
}

void RGB_SetColor(uint8_t r, uint8_t g, uint8_t b)
{
    s_cur_r = r;
    s_cur_g = g;
    s_cur_b = b;

    RGB_TIM->CCR2 = r;   /* RED   -> CH2 */
    RGB_TIM->CCR3 = g;   /* GREEN -> CH3 */
    RGB_TIM->CCR4 = b;   /* BLUE  -> CH4 */
}

void RGB_FadeTo(uint8_t r, uint8_t g, uint8_t b,
                uint16_t steps, uint16_t step_delay_ms)
{
    int16_t start_r = s_cur_r;
    int16_t start_g = s_cur_g;
    int16_t start_b = s_cur_b;
    int16_t delta_r = (int16_t)r - start_r;
    int16_t delta_g = (int16_t)g - start_g;
    int16_t delta_b = (int16_t)b - start_b;
    uint16_t i;

    if (steps == 0) {
        RGB_SetColor(r, g, b);
        return;
    }

    for (i = 1; i <= steps; i++) {
        int16_t nr = start_r + (int16_t)(((int32_t)delta_r * i) / steps);
        int16_t ng = start_g + (int16_t)(((int32_t)delta_g * i) / steps);
        int16_t nb = start_b + (int16_t)(((int32_t)delta_b * i) / steps);

        if (nr < 0) nr = 0; else if (nr > 255) nr = 255;
        if (ng < 0) ng = 0; else if (ng > 255) ng = 255;
        if (nb < 0) nb = 0; else if (nb > 255) nb = 255;

        RGB_SetColor((uint8_t)nr, (uint8_t)ng, (uint8_t)nb);
        Delay_ms(step_delay_ms);
    }
}

/**
 * @brief  毫秒延时，查询 SysTick 计数标志，不开启中断
 * @note   SysTick 时钟源选择 HCLK。SystemCoreClock 已在 RGB_LED_Init() 中更新。
 */
void Delay_ms(uint32_t ms)
{
    uint32_t ticks_per_ms = SystemCoreClock / 1000UL;

    if (ticks_per_ms == 0) {
        ticks_per_ms = 1;
    }

    SysTick->LOAD = ticks_per_ms - 1UL;
    SysTick->VAL  = 0UL;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

    while (ms--) {
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0UL) {
            /* 等待 1ms 计数完成 */
        }
    }

    SysTick->CTRL = 0UL;
}

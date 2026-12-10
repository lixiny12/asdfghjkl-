/**
 * ************************************************************************
 * 野火指南者 STM32F103VET6 —— 七色灯循环
 * ---------------------------------------------------------------------------
 * 硬件依据：《野火_指南者原理图_2020-05-06.pdf》
 *   RGB LED（共阳）：公共端 3V3
 *   红 R -> PB5 / TIM3_CH2（部分重映射）
 *   绿 G -> PB0 / TIM3_CH3
 *   蓝 B -> PB1 / TIM3_CH4
 *   低电平点亮，PWM 占空比越大越亮。
 *
 * 功能：按 红→橙→黄→绿→青→蓝→紫 的顺序平滑循环点亮七种颜色，
 *       每种颜色先渐变过渡，再保持一段时间，如此往复。
 *
 * 使用：把本文件与 bsp_rgb_led.c/.h 一起加入 STM32F10x 标准库工程模板
 *       （含 startup_stm32f10x_hd.s、system_stm32f10x.c 及 stm32f10x_std_periph_lib），
 *       编译下载即可。芯片为 STM32F103VET6（大容量 HD，256KB Flash）。
 * ************************************************************************
 */

#include "stm32f10x.h"
#include "bsp_rgb_led.h"

/* 七种颜色，RGB888 格式：0xRRGGBB */
typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} RGB_Color_TypeDef;

static const RGB_Color_TypeDef COLOR_TABLE[7] = {
    { 255,   0,   0 },   /* 0 红   */
    { 255, 128,   0 },   /* 1 橙   */
    { 255, 255,   0 },   /* 2 黄   */
    {   0, 255,   0 },   /* 3 绿   */
    {   0, 255, 255 },   /* 4 青   */
    {   0,   0, 255 },   /* 5 蓝   */
    { 128,   0, 255 }    /* 6 紫   */
};

#define COLOR_COUNT        (sizeof(COLOR_TABLE) / sizeof(COLOR_TABLE[0]))
#define FADE_STEPS         40      /* 颜色渐变步数 */
#define FADE_STEP_DELAY    12      /* 每步延时，单位 ms */
#define COLOR_HOLD_MS      200     /* 每种颜色保持时间，单位 ms */

int main(void)
{
    uint8_t i;

    RGB_LED_Init();     /* 内部已调用 SystemCoreClockUpdate() */

    while (1) {
        for (i = 0; i < COLOR_COUNT; i++) {
            /* 从当前颜色平滑过渡到目标颜色，约 40*12 = 480ms */
            RGB_FadeTo(COLOR_TABLE[i].r,
                       COLOR_TABLE[i].g,
                       COLOR_TABLE[i].b,
                       FADE_STEPS,
                       FADE_STEP_DELAY);

            /* 保持当前颜色一段时间 */
            Delay_ms(COLOR_HOLD_MS);
        }
    }
}

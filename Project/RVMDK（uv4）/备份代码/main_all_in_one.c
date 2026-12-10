/**
 * ************************************************************************
 * 野火指南者 STM32F103VET6 —— 七色灯循环（单文件 · 零库依赖版）
 * ---------------------------------------------------------------------------
 * 这个文件不调用任何 STM32 标准库函数，只直接操作寄存器，
 * 因此不需要 stm32f10x_tim.c / stm32f10x_gpio.c / stm32f10x_rcc.c，
 * 也不会出现 “Undefined symbol TIM_xxx” 这类链接错误。
 *
 * 需要的东西只有：
 *   1. 启动文件 startup_stm32f10x_hd.s（它会调用 SystemInit 把时钟配到 72MHz）
 *   2. C 编译器（本文件只包含 <stdint.h>）
 *
 * 硬件（来自《野火_指南者原理图_2020-05-06.pdf》）：
 *   RGB 灯共阳接 3V3；R=PB5(TIM3_CH2，需部分重映射)，G=PB0(CH3)，B=PB1(CH4)；
 *   低电平点亮。用 TIM3 PWM 做 256 级亮度混合。
 *
 * 效果：红→橙→黄→绿→青→蓝→紫 平滑渐变循环。
 * ************************************************************************
 */

#include <stdint.h>

/* ----------------------------- 寄存器地址 --------------------------------- */
#define RCC_BASE          0x40021000UL
#define AFIO_BASE         0x40010000UL
#define GPIOB_BASE        0x40010C00UL
#define TIM3_BASE         0x40000400UL

#define RCC_APB2ENR       (*(volatile uint32_t *)(RCC_BASE   + 0x18UL))
#define RCC_APB1ENR       (*(volatile uint32_t *)(RCC_BASE   + 0x1CUL))
#define AFIO_MAPR         (*(volatile uint32_t *)(AFIO_BASE  + 0x04UL))

#define GPIOB_CRL         (*(volatile uint32_t *)(GPIOB_BASE + 0x00UL))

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

/* ------------------------------ 毫秒延时 ---------------------------------- */
/**
 * 粗略延时，不依赖 SysTick 时钟假设，也不依赖 SystemCoreClock。
 * 实际时间与主频有关，72MHz 下大约 1ms/单位；只要节奏“有规律”即可。
 */
static void Delay_ms(uint32_t ms)
{
    volatile uint32_t i;

    while (ms--) {
        for (i = 0; i < 18000UL; i++) {
        }
    }
}

/* ---------------------------- RGB 初始化 ---------------------------------- */
static void RGB_Init(void)
{
    /* 1. 开时钟：AFIO(bit0)、GPIOB(bit3)、TIM3(APB1ENR bit1) */
    RCC_APB2ENR |= (1UL << 0) | (1UL << 3);
    RCC_APB1ENR |= (1UL << 1);

    /* 2. TIM3 部分重映射：CH1->PB4, CH2->PB5, CH3->PB0, CH4->PB1
     *    AFIO_MAPR 的 TIM3_REMAP 是 bit[11:10]，写 10b 表示部分重映射 */
    AFIO_MAPR &= ~(0x3UL << 10);
    AFIO_MAPR |=  (0x2UL << 10);

    /* 3. PB0/PB1/PB5 配置为复用推挽输出、50MHz
     *    CRL 中每脚 4 位：CNF[1:0]=10(复用推挽), MODE[1:0]=11(50MHz) -> 0xB */
    GPIOB_CRL &= ~(0xFUL << (4UL * 0));
    GPIOB_CRL |=  (0xBUL << (4UL * 0));   /* PB0 绿 */

    GPIOB_CRL &= ~(0xFUL << (4UL * 1));
    GPIOB_CRL |=  (0xBUL << (4UL * 1));   /* PB1 蓝 */

    GPIOB_CRL &= ~(0xFUL << (4UL * 5));
    GPIOB_CRL |=  (0xBUL << (4UL * 5));   /* PB5 红 */

    /* 4. TIM3 时基：72MHz/(71+1)=1MHz，ARR=255 -> PWM 约 3.9kHz */
    TIM3_CR1  = 0UL;
    TIM3_PSC  = 71UL;
    TIM3_ARR  = 255UL;
    TIM3_CCR2 = 0UL;
    TIM3_CCR3 = 0UL;
    TIM3_CCR4 = 0UL;

    /* 5. 通道模式：PWM mode 1 (OCxM=110b)，开启预装载
     *    CH2 在 CCMR1 的 bit[14:12]，OC2PE 在 bit11，CC2S 在 bit[9:8] */
    TIM3_CCMR1 &= ~(0x7B00UL);
    TIM3_CCMR1 |=  (0x6800UL);   /* OC2M=6, OC2PE=1 */

    /*    CH3 在 CCMR2 的 bit[6:4]/bit3，CH4 在 bit[14:12]/bit11 */
    TIM3_CCMR2 &= ~(0x7B7BUL);
    TIM3_CCMR2 |=  (0x6868UL);   /* CH3 和 CH4 都是 PWM1 + 预装载 */

    /* 6. 使能 CH2/CH3/CH4，极性为低（共阳 LED：低电平点亮）
     *    CC2E/CC2P=bit4/5, CC3E/CC3P=bit8/9, CC4E/CC4P=bit12/13 */
    TIM3_CCER &= ~(0x3330UL);
    TIM3_CCER |=  (0x3330UL);

    /* 7. 产生更新事件装载 PSC/ARR，然后使能 ARPE 并启动定时器 */
    TIM3_EGR = 0x01UL;
    TIM3_CR1 = (1UL << 7) | 1UL;   /* ARPE=1, CEN=1 */
}

/* ------------------------------ 设置颜色 ---------------------------------- */
static void RGB_SetColor(uint8_t r, uint8_t g, uint8_t b)
{
    TIM3_CCR2 = r;   /* 红 -> CH2 */
    TIM3_CCR3 = g;   /* 绿 -> CH3 */
    TIM3_CCR4 = b;   /* 蓝 -> CH4 */
}

/* 记录上一次颜色，供渐变使用 */
static uint8_t s_last_r = 0;
static uint8_t s_last_g = 0;
static uint8_t s_last_b = 0;

static void RGB_FadeTo(uint8_t r, uint8_t g, uint8_t b,
                       uint16_t steps, uint16_t step_delay_ms)
{
    int16_t start_r = s_last_r;
    int16_t start_g = s_last_g;
    int16_t start_b = s_last_b;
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

/* ------------------------------ 七色颜色表 -------------------------------- */
typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} RGB_Color_TypeDef;

static const RGB_Color_TypeDef COLOR_TABLE[7] = {
    { 255,   0,   0 },   /* 红   */
    { 255, 128,   0 },   /* 橙   */
    { 255, 255,   0 },   /* 黄   */
    {   0, 255,   0 },   /* 绿   */
    {   0, 255, 255 },   /* 青   */
    {   0,   0, 255 },   /* 蓝   */
    { 128,   0, 255 }    /* 紫   */
};

#define COLOR_COUNT       (sizeof(COLOR_TABLE) / sizeof(COLOR_TABLE[0]))
#define FADE_STEPS        40
#define FADE_STEP_DELAY   12
#define COLOR_HOLD_MS     200

/* -------------------------------- 主函数 ---------------------------------- */
int main(void)
{
    uint8_t i;

    RGB_Init();

    /* 上电先全亮白光 1 秒，用来确认硬件和 PWM 已经工作。
       如果这一步都不亮，请先烧录 test_led_on.c 排查硬件/下载。 */
    RGB_SetColor(255, 255, 255);
    Delay_ms(1000);

    while (1) {
        for (i = 0; i < COLOR_COUNT; i++) {
            RGB_FadeTo(COLOR_TABLE[i].r,
                       COLOR_TABLE[i].g,
                       COLOR_TABLE[i].b,
                       FADE_STEPS,
                       FADE_STEP_DELAY);

            s_last_r = COLOR_TABLE[i].r;
            s_last_g = COLOR_TABLE[i].g;
            s_last_b = COLOR_TABLE[i].b;

            Delay_ms(COLOR_HOLD_MS);
        }
    }
}

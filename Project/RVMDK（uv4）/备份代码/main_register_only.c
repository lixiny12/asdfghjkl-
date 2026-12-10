/**
 * ************************************************************************
 * 寄存器版七色灯 —— 无标准库依赖（备用方案）
 * ---------------------------------------------------------------------------
 * 适用：STM32F103VET6（野火指南者），只要工程里有启动文件即可编译，
 *       不需要 stm32f10x_std_periph_lib。若你用的是标准库模板，请改用
 *       main.c + bsp_rgb_led.c/.h（PWM 混色，效果更好）。
 *
 * 硬件：RGB 共阳 -> 3V3；R=PB5, G=PB0, B=PB1；低电平点亮。
 * 本版用普通 GPIO 开关三路颜色，得到 7 种混色：
 *       红、绿、蓝、黄、青、紫(品红)、白。
 * ************************************************************************
 */

#include <stdint.h>

/* ----------------------------- 寄存器地址 -------------------------------- */
#define RCC_BASE          0x40021000UL
#define GPIOB_BASE        0x40010C00UL
#define SYSTICK_BASE      0xE000E010UL

#define RCC_APB2ENR       (*(volatile uint32_t *)(RCC_BASE    + 0x18UL))
#define GPIOB_CRL         (*(volatile uint32_t *)(GPIOB_BASE  + 0x00UL))
#define GPIOB_BSRR        (*(volatile uint32_t *)(GPIOB_BASE  + 0x10UL))

#define STK_CTRL          (*(volatile uint32_t *)(SYSTICK_BASE + 0x00UL))
#define STK_LOAD          (*(volatile uint32_t *)(SYSTICK_BASE + 0x04UL))
#define STK_VAL           (*(volatile uint32_t *)(SYSTICK_BASE + 0x08UL))

/* ------------------------------ LED 位定义 -------------------------------- */
#define LED_R             (1UL << 5)    /* PB5 红 */
#define LED_G             (1UL << 0)    /* PB0 绿 */
#define LED_B             (1UL << 1)    /* PB1 蓝 */
#define LED_ALL           (LED_R | LED_G | LED_B)

/* 7 种颜色（要点亮的颜色通道组合） */
static const uint32_t COLOR_MASK[7] = {
    LED_R,             /* 红   */
    LED_G,             /* 绿   */
    LED_B,             /* 蓝   */
    LED_R | LED_G,     /* 黄   */
    LED_G | LED_B,     /* 青   */
    LED_R | LED_B,     /* 紫/品红 */
    LED_R | LED_G | LED_B  /* 白 */
};

/* ------------------------------ 延时函数 ---------------------------------- */
/**
 * @brief  毫秒延时（查询 SysTick，不开中断）
 * @note   SysTick 使用 HCLK/8。若 SystemInit() 已把系统配成 72MHz，
 *         HCLK/8 = 9MHz，LOAD=8999 即约 1ms；若仍是 8MHz HSI，则约 9ms/单位，
 *         只是节奏慢一些，不影响“有规律循环”的效果。
 */
static void Delay_ms(uint32_t ms)
{
    STK_CTRL = 0UL;                 /* 先关闭，时钟源选 HCLK/8 */
    STK_LOAD = 9000UL - 1UL;
    STK_VAL  = 0UL;
    STK_CTRL = 1UL;                 /* 使能 SysTick */

    while (ms--) {
        while ((STK_CTRL & (1UL << 16)) == 0UL) {  /* 等 COUNTFLAG */
        }
    }

    STK_CTRL = 0UL;
}

/* ------------------------------ GPIO 初始化 -------------------------------- */
static void RGB_GPIO_Init(void)
{
    /* 1. 使能 GPIOB 时钟（APB2ENR 位 3） */
    RCC_APB2ENR |= (1UL << 3);

    /* 2. 配置 PB0、PB1、PB5 为通用推挽输出，50MHz
     *    CRL 中每个引脚占 4 位：CNF[1:0]=00(推挽)，MODE[1:0]=11(50MHz) -> 0x3 */
    GPIOB_CRL &= ~(0xFUL << (4UL * 0));
    GPIOB_CRL |=  (0x3UL << (4UL * 0));   /* PB0 绿 */

    GPIOB_CRL &= ~(0xFUL << (4UL * 1));
    GPIOB_CRL |=  (0x3UL << (4UL * 1));   /* PB1 蓝 */

    GPIOB_CRL &= ~(0xFUL << (4UL * 5));
    GPIOB_CRL |=  (0x3UL << (4UL * 5));   /* PB5 红 */

    /* 3. 初始全灭：共阳接法，输出高电平熄灭 */
    GPIOB_BSRR = LED_ALL;
}

/* ------------------------------ 设置颜色 ---------------------------------- */
static void RGB_SetMask(uint32_t on_mask)
{
    /* 先全部置高（熄灭），再把需要点亮的位置低 */
    GPIOB_BSRR = LED_ALL;
    GPIOB_BSRR = (on_mask << 16);
}

/* ------------------------------- 主函数 ----------------------------------- */
int main(void)
{
    uint8_t i;

    RGB_GPIO_Init();

    while (1) {
        for (i = 0; i < 7; i++) {
            RGB_SetMask(COLOR_MASK[i]);
            Delay_ms(200);          /* 每种颜色保持约 0.2 秒 */
        }
    }
}

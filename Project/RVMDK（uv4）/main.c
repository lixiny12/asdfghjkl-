/**
 * ************************************************************************
 * ??????? —— ??????(????)
 * ---------------------------------------------------------------------------
 * ??:STM32F103VET6(?????),??????????????,
 *       ??? stm32f10x_std_periph_lib???????????,???
 *       main.c + bsp_rgb_led.c/.h(PWM ??,????)?
 *
 * ??:RGB ?? -> 3V3;R=PB5, G=PB0, B=PB1;??????
 * ????? GPIO ??????,?? 7 ???:
 *       ???????????(??)???
 * ************************************************************************
 */

#include <stdint.h>

/* ----------------------------- ????? -------------------------------- */
#define RCC_BASE          0x40021000UL
#define GPIOB_BASE        0x40010C00UL
#define SYSTICK_BASE      0xE000E010UL

#define RCC_APB2ENR       (*(volatile uint32_t *)(RCC_BASE    + 0x18UL))
#define GPIOB_CRL         (*(volatile uint32_t *)(GPIOB_BASE  + 0x00UL))
#define GPIOB_BSRR        (*(volatile uint32_t *)(GPIOB_BASE  + 0x10UL))

#define STK_CTRL          (*(volatile uint32_t *)(SYSTICK_BASE + 0x00UL))
#define STK_LOAD          (*(volatile uint32_t *)(SYSTICK_BASE + 0x04UL))
#define STK_VAL           (*(volatile uint32_t *)(SYSTICK_BASE + 0x08UL))

/* ------------------------------ LED ??? -------------------------------- */
#define LED_R             (1UL << 5)    /* PB5 ? */
#define LED_G             (1UL << 0)    /* PB0 ? */
#define LED_B             (1UL << 1)    /* PB1 ? */
#define LED_ALL           (LED_R | LED_G | LED_B)

/* 7 ???(??????????) */
static const uint32_t COLOR_MASK[7] = {
    LED_R,             /* ?   */
    LED_G,             /* ?   */
    LED_B,             /* ?   */
    LED_R | LED_G,     /* ?   */
    LED_G | LED_B,     /* ?   */
    LED_R | LED_B,     /* ?/?? */
    LED_R | LED_G | LED_B  /* ? */
};

/* ------------------------------ ???? ---------------------------------- */
/**
 * @brief  ????(?? SysTick,????)
 * @note   SysTick ?? HCLK/8?? SystemInit() ?????? 72MHz,
 *         HCLK/8 = 9MHz,LOAD=8999 ?? 1ms;??? 8MHz HSI,?? 9ms/??,
 *         ???????,???“?????”????
 */
static void Delay_ms(uint32_t ms)
{
    STK_CTRL = 0UL;                 /* ???,???? HCLK/8 */
    STK_LOAD = 9000UL - 1UL;
    STK_VAL  = 0UL;
    STK_CTRL = 1UL;                 /* ?? SysTick */

    while (ms--) {
        while ((STK_CTRL & (1UL << 16)) == 0UL) {  /* ? COUNTFLAG */
        }
    }

    STK_CTRL = 0UL;
}

/* ------------------------------ GPIO ??? -------------------------------- */
static void RGB_GPIO_Init(void)
{
    /* 1. ?? GPIOB ??(APB2ENR ? 3) */
    RCC_APB2ENR |= (1UL << 3);

    /* 2. ?? PB0?PB1?PB5 ???????,50MHz
     *    CRL ?????? 4 ?:CNF[1:0]=00(??),MODE[1:0]=11(50MHz) -> 0x3 */
    GPIOB_CRL &= ~(0xFUL << (4UL * 0));
    GPIOB_CRL |=  (0x3UL << (4UL * 0));   /* PB0 ? */

    GPIOB_CRL &= ~(0xFUL << (4UL * 1));
    GPIOB_CRL |=  (0x3UL << (4UL * 1));   /* PB1 ? */

    GPIOB_CRL &= ~(0xFUL << (4UL * 5));
    GPIOB_CRL |=  (0x3UL << (4UL * 5));   /* PB5 ? */

    /* 3. ????:????,??????? */
    GPIOB_BSRR = LED_ALL;
}

/* ------------------------------ ???? ---------------------------------- */
static void RGB_SetMask(uint32_t on_mask)
{
    /* ?????(??),?????????? */
    GPIOB_BSRR = LED_ALL;
    GPIOB_BSRR = (on_mask << 16);
}

/* ------------------------------- ??? ----------------------------------- */
int main(void)
{
    uint8_t i;

    RGB_GPIO_Init();

    while (1) {
        for (i = 0; i < 7; i++) {
            RGB_SetMask(COLOR_MASK[i]);
            Delay_ms(200);          /* ??????? 0.2 ? */
        }
    }
}

/**
 * 纯 PWM 测试：只用 TIM3 输出固定 100% 占空比，不调用延时、不做渐变。
 * 正常现象：RGB 灯常亮白光。
 *
 * 如果本文件亮、但 main_all_in_one.c 不亮：
 *   -> TIM3 配置没问题，问题出在 SysTick 延时或渐变逻辑。
 * 如果本文件也不亮：
 *   -> TIM3 寄存器配置还有问题，把本文件现象告诉我，我继续改。
 */

#include <stdint.h>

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

static void TIM3_RGB_Init(void)
{
    RCC_APB2ENR |= (1UL << 0) | (1UL << 3);   /* AFIO + GPIOB */
    RCC_APB1ENR |= (1UL << 1);                /* TIM3 */

    AFIO_MAPR &= ~(0x3UL << 10);
    AFIO_MAPR |=  (0x2UL << 10);              /* TIM3 部分重映射: CH2->PB5 */

    GPIOB_CRL &= ~(0xFUL <<  0); GPIOB_CRL |= (0xBUL <<  0);  /* PB0 */
    GPIOB_CRL &= ~(0xFUL <<  4); GPIOB_CRL |= (0xBUL <<  4);  /* PB1 */
    GPIOB_CRL &= ~(0xFUL << 20); GPIOB_CRL |= (0xBUL << 20);  /* PB5 */

    TIM3_CR1 = 0UL;
    TIM3_PSC = 71UL;
    TIM3_ARR = 255UL;

    TIM3_CCR2 = 0UL;
    TIM3_CCR3 = 0UL;
    TIM3_CCR4 = 0UL;

    TIM3_CCMR1 &= ~(0x7B00UL);
    TIM3_CCMR1 |=  (0x6800UL);   /* CH2: PWM1 + 预装载 */

    TIM3_CCMR2 &= ~(0x7B7BUL);
    TIM3_CCMR2 |=  (0x6868UL);   /* CH3/CH4: PWM1 + 预装载 */

    TIM3_CCER &= ~(0x3330UL);
    TIM3_CCER |=  (0x3330UL);    /* 使能 CH2/3/4，极性低 */

    TIM3_EGR = 0x01UL;
    TIM3_CR1 = (1UL << 7) | 1UL; /* ARPE + CEN */
}

int main(void)
{
    TIM3_RGB_Init();

    /* 100% 占空比：共阳 LED 低电平点亮，所以应该常亮白光 */
    TIM3_CCR2 = 255UL;
    TIM3_CCR3 = 255UL;
    TIM3_CCR4 = 255UL;

    while (1) {
    }
}

/**
 * 最小测试：不靠定时器、不靠延时，直接把 RGB 三个引脚拉低。
 * 如果程序正常运行，RGB 灯应该常亮白色。
 *
 * 用法：用本文件替换工程里的 main.c，编译下载后复位。
 * 如果这样都不亮，说明问题不在 PWM 代码，而在：
 *   - 程序没有真正下载进去 / BOOT0 不是 0
 *   - 开发板没供电
 *   - 灯或限流电阻焊接/连接问题
 *   - 你用的板子引脚和指南者原理图不一致
 */

#include <stdint.h>

#define RCC_APB2ENR   (*(volatile uint32_t *)0x40021018UL)
#define GPIOB_CRL     (*(volatile uint32_t *)0x40010C00UL)
#define GPIOB_BSRR    (*(volatile uint32_t *)0x40010C10UL)

int main(void)
{
    uint32_t led_pins = (1UL << 0) | (1UL << 1) | (1UL << 5);  /* PB0 PB1 PB5 */

    /* 开 GPIOB 时钟 */
    RCC_APB2ENR |= (1UL << 3);

    /* PB0/PB1/PB5 设为通用推挽输出 50MHz (CNF=00, MODE=11 -> 0x3) */
    GPIOB_CRL &= ~((0xFUL << (4UL * 0)) |
                   (0xFUL << (4UL * 1)) |
                   (0xFUL << (4UL * 5)));
    GPIOB_CRL |=  ((0x3UL << (4UL * 0)) |
                   (0x3UL << (4UL * 1)) |
                   (0x3UL << (4UL * 5)));

    /* 共阳 LED：输出低电平点亮。BSRR 高 16 位写 1 = 对应引脚输出低 */
    GPIOB_BSRR = led_pins << 16;

    while (1) {
    }
}

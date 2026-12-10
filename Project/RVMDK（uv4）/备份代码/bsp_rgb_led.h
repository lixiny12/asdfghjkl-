#ifndef __BSP_RGB_LED_H
#define __BSP_RGB_LED_H

#include "stm32f10x.h"

/*
 * 野火“指南者”STM32F103VET6 开发板 RGB 灯硬件连接
 * -------------------------------------------------------------
 * 灯是共阳接法：公共端接 3V3，三个阴极分别接 MCU 引脚。
 *   红 R -> PB5  (TIM3_CH2，需要 GPIO_PartialRemap_TIM3 部分重映射)
 *   绿 G -> PB0  (TIM3_CH3)
 *   蓝 B -> PB1  (TIM3_CH4)
 * 因此：输出低电平 = 点亮，输出高电平 = 熄灭。
 *
 * 本文件用 TIM3 产生 3 路 PWM，占空比 0~255 对应每个颜色通道的亮度。
 */

#define RGB_TIM                TIM3
#define RGB_TIM_CLK            RCC_APB1Periph_TIM3
#define RGB_GPIO_CLK           (RCC_APB2Periph_GPIOB | RCC_APB2Periph_AFIO)

#define RGB_RED_PORT           GPIOB
#define RGB_RED_PIN            GPIO_Pin_5
#define RGB_GREEN_PORT         GPIOB
#define RGB_GREEN_PIN          GPIO_Pin_0
#define RGB_BLUE_PORT          GPIOB
#define RGB_BLUE_PIN           GPIO_Pin_1

/* 初始化 RGB 灯（GPIO + TIM3 PWM），初始为全灭 */
void RGB_LED_Init(void);

/* 立即设置颜色。r/g/b 取值范围 0~255，0=熄灭，255=最亮 */
void RGB_SetColor(uint8_t r, uint8_t g, uint8_t b);

/* 从当前颜色平滑过渡到目标颜色，steps=过渡步数，step_delay_ms=每步延时 */
void RGB_FadeTo(uint8_t r, uint8_t g, uint8_t b,
                uint16_t steps, uint16_t step_delay_ms);

/* 毫秒级延时（基于 SysTick，不占用中断） */
void Delay_ms(uint32_t ms);

#endif /* __BSP_RGB_LED_H */

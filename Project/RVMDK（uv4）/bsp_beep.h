#ifndef __BSP_BEEP_H
#define __BSP_BEEP_H

#include "stm32f10x.h"

/* 
 * BEEP ? --> PA8(J20),
 * 
 * 
 */
#define macBEEP_GPIO_PORT    GPIOA
#define macBEEP_GPIO_CLK     RCC_APB2Periph_GPIOA
#define macBEEP_GPIO_PIN     GPIO_Pin_8

#define ON  1
#define OFF 0

/* 
 * 
 */
void BEEP_GPIO_Config(void);
void BEEP_On(void);
void BEEP_Off(void);

#endif /* __BSP_BEEP_H */
/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   第四次培训作业：PWM 驱动 SG90 舵机
  ******************************************************************************
  */
/* USER CODE END Header */

#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f1xx_hal.h"

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* Private defines -----------------------------------------------------------
 * 引脚分配（对应文档 9.3）：
 *   PA0  TIM2_CH1  舵机信号（定时器复用，见 servo.c）
 *   PB8  SCL       OLED 软件 IIC
 *   PB9  SDA       OLED 软件 IIC
 *   PA9  TX        USART1 -> CH340 RX
 *   PA10 RX        USART1 -> CH340 TX
 *   PA1  KEY_UP    进阶 A：角度 +15°
 *   PA2  KEY_DN    进阶 A：角度 -15°
 *   PC13 板载 LED  低电平点亮，做“程序活着”的心跳灯
 *   PA13/PA14      留给 SWD 下载，不能占用
 */
#define KEY_UP_Pin GPIO_PIN_1
#define KEY_UP_GPIO_Port GPIOA
#define KEY_DN_Pin GPIO_PIN_2
#define KEY_DN_GPIO_Port GPIOA
#define SCL_Pin GPIO_PIN_8
#define SCL_GPIO_Port GPIOB
#define SDA_Pin GPIO_PIN_9
#define SDA_GPIO_Port GPIOB
#define LED_BOARD_Pin GPIO_PIN_13
#define LED_BOARD_GPIO_Port GPIOC

/* 按键有效电平：按键一端接 GND（内部上拉）时按下读到 0 -> 填 1
 * 如果按键一端接的是 3V3（按下读到 1），把这里改成 0 */
#define KEY_ACTIVE_LOW 1
#define KEY_PRESSED(state) (KEY_ACTIVE_LOW ? ((state) == GPIO_PIN_RESET) \
                                           : ((state) == GPIO_PIN_SET))

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */

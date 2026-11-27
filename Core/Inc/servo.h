/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    servo.h
  * @brief   SG90 舵机驱动：TIM2_CH1 输出 50Hz PWM
  ******************************************************************************
  */
/* USER CODE END Header */

#ifndef __SERVO_H
#define __SERVO_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"

extern TIM_HandleTypeDef htim2;

/* 角度 <-> 脉宽 的标定参数：觉得角度不对就只改这四个数
 * 0° 对应 SERVO_CCR_0 微秒，180° 对应 SERVO_CCR_180 微秒
 * SG90 手册行程 500~2500us 对应 0~180°，所以取 500 / 2500 吃满行程
 * 若换成 270° 型号：ANGLE_MAX 改 270，脉宽仍取 500 / 2500
 * 推导过程与两端取值的依据见根目录《参数表.md》
 */
#define SERVO_ANGLE_MIN   0.0f
#define SERVO_ANGLE_MAX   180.0f
#define SERVO_CCR_0       500
#define SERVO_CCR_180     2500

void     Servo_Init(void);
uint16_t AngleToCCR(float angle);
void     Servo_SetAngle(float angle);

#ifdef __cplusplus
}
#endif

#endif /* __SERVO_H */

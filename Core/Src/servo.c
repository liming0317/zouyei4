/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    servo.c
  * @brief   SG90 舵机驱动
  *
  * 时钟与参数推导（写进 README 的就是这一段）：
  *   TIM2 挂在 APB1 上。APB1 分频系数为 2（36MHz），
  *   但 F1 的时钟树在 APB1 分频 != 1 时，会把送给定时器的时钟自动 x2，
  *   所以 TIM2 的实际计数时钟是 72MHz。
  *
  *   目标频率 50Hz  -> 周期 20ms
  *   让 1 个计数 = 1us  : PSC = 72MHz / 1MHz - 1 = 71
  *   20ms 对应 20000 个计数 : ARR = 20000 - 1 = 19999
  *   验算：72MHz / (71+1) / (19999+1) = 50Hz
  *
  *   好处：CCR 的数值就等于脉宽微秒数（1.5ms 中位 -> CCR 1500）。
  ******************************************************************************
  */
/* USER CODE END Header */

#include "servo.h"

TIM_HandleTypeDef htim2;

/**
  * @brief TIM2 底层初始化：开时钟、把 PA0 配成复用推挽（TIM2_CH1）
  */
void HAL_TIM_PWM_MspInit(TIM_HandleTypeDef *htim)
{
  if(htim->Instance == TIM2)
  {
    __HAL_RCC_TIM2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = GPIO_PIN_0;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
  }
}

/**
  * @brief 初始化 TIM2 的时基与 CH1 PWM，并启动输出
  * @note  初始化先输出 1.5ms 中位，紧接着 main 会定位到序列首点 0°
  */
void Servo_Init(void)
{
  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 71;                       /* 72MHz -> 1MHz，1 个计数 = 1us */
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 19999;                       /* 20000us = 20ms -> 50Hz */
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_PWM_Init(&htim2) != HAL_OK)
  {
    Error_Handler();
  }

  TIM_OC_InitTypeDef sConfigOC = {0};
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 1500;                          /* 1.5ms 中位 */
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim2, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }

  HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);
}

/**
  * @brief 角度 -> CCR
  * @param angle 目标角度 0~180（度）
  * @retval 写进 CCR 的计数值（1 个计数 = 1us）
  * @note  两端用 SERVO_CCR_0 / SERVO_CCR_180 两个宏，默认 500 / 2500us，
  *        即 SG90 手册的 0°/180° 极点；90° 正好落在 1500us。
  */
uint16_t AngleToCCR(float angle)
{
  if (angle < SERVO_ANGLE_MIN) angle = SERVO_ANGLE_MIN;
  if (angle > SERVO_ANGLE_MAX) angle = SERVO_ANGLE_MAX;
  return (uint16_t)(SERVO_CCR_0 +
         (angle - SERVO_ANGLE_MIN) *
         (SERVO_CCR_180 - SERVO_CCR_0) /
         (SERVO_ANGLE_MAX - SERVO_ANGLE_MIN));
}

/**
  * @brief 把角度写到比较寄存器，舵机转到对应位置
  * @note  新占空比要等下一个更新事件（<=20ms）才生效，改完不用急着判断
  */
void Servo_SetAngle(float angle)
{
  __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, AngleToCCR(angle));
}

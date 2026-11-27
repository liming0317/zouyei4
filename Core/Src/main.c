/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : 第四次培训综合作业
  *                   用 TIM2_CH1 的 50Hz PWM 驱动 SG90 舵机按 0/45/90/135/180°
  *                   依次转动，OLED 显示 Target / CCR / Pulse，串口同步打印。
  *                   进阶 A：PA1 加 15°，PA2 减 15°，限幅 0~180°。
  ******************************************************************************
  */
/* USER CODE END Header */

#include "main.h"
#include "usart.h"
#include "gpio.h"
#include "servo.h"
#include "OLED.h"
#include <stdio.h>

void SystemClock_Config(void);

/* 序列每个点的停留时间（题目要求 1 秒） */
#define SEQ_DWELL_MS 1000

/* 标定模式：1 = 开机从 500us 慢慢扫到 2500us，专门用来量舵机的真实行程；
 * 交作业前必须改回 0 */
#define CALIB_MODE 0

/* 第 4 行调试信息：K:上键/下键电平  T:本步已过的毫秒数
 * 交作业前如果想只留三行，把这里改成 0 即可 */
#define SHOW_DEBUG 1

/* Private variables ---------------------------------------------------------*/
static float    target_angle = 0.0f;     /* 当前目标角度，开机即序列首点 0° */
static uint8_t  manual_mode  = 0;        /* 按键介入后就不再跑自动序列 */
static uint8_t  seq_step     = 0;        /* 自动序列执行到第几个 */
static uint32_t seq_tick     = 0;        /* 序列计时 */
static uint32_t led_tick     = 0;        /* 心跳灯计时 */
#if SHOW_DEBUG
static uint32_t dbg_tick     = 0;        /* 第 4 行刷新计时 */
static uint16_t key_fire_cnt = 0;        /* 按键真正触发的次数，现场排查用 */
#endif

static const float SEQ[5] = {0.0f, 45.0f, 90.0f, 135.0f, 180.0f};

/* Private function prototypes -----------------------------------------------*/
static void OLED_ShowAll(float angle, uint16_t ccr);
static void Servo_Apply(float angle);
static void KEY_Scan(void);

/* USER CODE BEGIN 0 */
/**
  * @brief printf 重定向：GCC/newlib 走的是 _write，不是 Keil 的 __io_putchar
  * @note  这里是阻塞发送。每次只在角度变化时打印几十字节，约 3ms，够用。
  */
int _write(int file, char *ptr, int len)
{
  (void)file;
  HAL_UART_Transmit(&huart1, (uint8_t *)ptr, (uint16_t)len, 100);
  return len;
}

/**
  * @brief OLED 三行固定格式显示
  */
static void OLED_ShowAll(float angle, uint16_t ccr)
{
  /* 第 1 行：目标角度 */
  OLED_ShowString(1, 1,  "Target:");
  OLED_ShowNum(1, 9, (uint32_t)angle, 3);
  OLED_ShowString(1, 12, "deg");

  /* 第 2 行：实际写进 CCR 的值 */
  OLED_ShowString(2, 1,  "CCR   :");
  OLED_ShowNum(2, 9, (uint32_t)ccr, 4);

  /* 第 3 行：换算出来的脉宽，拆成整数和小数显示，避开浮点打印 */
  OLED_ShowString(3, 1,  "Pulse :");
  OLED_ShowNum(3, 9, (uint32_t)(ccr / 1000), 1);
  OLED_ShowString(3, 10, ".");
  OLED_ShowNum(3, 11, (uint32_t)(ccr % 1000), 3);
  OLED_ShowString(3, 14, "ms");
}

/**
  * @brief 改角度并把 PWM / OLED / 串口一次刷新到位，保证三者一致
  */
static void Servo_Apply(float angle)
{
  uint16_t ccr;

  target_angle = angle;
  ccr = AngleToCCR(angle);
  Servo_SetAngle(angle);
  OLED_ShowAll(angle, ccr);
  seq_tick = HAL_GetTick();          /* 每一次动作都重新计时，保证停留时间准确 */
  printf("Target=%3d  CCR=%4d  Pulse=%d.%03dms\r\n",
         (int)angle, ccr, ccr / 1000, ccr % 1000);
}

#if SHOW_DEBUG
/**
  * @brief 第 4 行调试：K:上键/下键是否按下（1=按下）  N:按键已触发次数
  */
static void OLED_ShowDebug(uint8_t k1, uint8_t k2)
{
  OLED_ShowString(4, 1,  "K:");
  OLED_ShowNum(4, 3, k1, 1);
  OLED_ShowString(4, 4,  "/");
  OLED_ShowNum(4, 5, k2, 1);
  OLED_ShowString(4, 8,  "N:");
  OLED_ShowNum(4, 10, key_fire_cnt, 3);
}
#endif

/* ---------------- 按键消抖参数 ----------------
 * 每 KEY_SCAN_MS 采样一次引脚，必须连续 KEY_STABLE_CNT 次采样一致，才承认电平变化。
 * 5ms × 4 = 20ms，正好覆盖机械触点 5~20ms 的抖动；响应延迟也只有 20ms，人感觉不到。
 * 一次按下只走一步：按下（稳定）时动作一次，之后必须松手再按才走第二步，
 * 按住不放不会连续转。 */
#define KEY_SCAN_MS    5      /* 采样周期（ms） */
#define KEY_STABLE_CNT 4      /* 连续几次一致才算稳定，4 × 5ms = 20ms */
#define KEY_STEP_DEG   15.0f  /* 每按一次转多少度 */

typedef struct
{
  uint8_t  raw;        /* 上一次采样到的原始电平（已翻成“按下=1”） */
  uint8_t  cnt;        /* 连续相同的采样次数 */
  uint8_t  stable;     /* 消抖后的稳定状态，1 = 按下 */
  uint8_t  armed;      /* 1 = 已重置，允许这次按下动作；0 = 等松手再重置 */
  uint32_t scan_tick;  /* 本键下一次允许采样的时刻 */
} KeyState;

static KeyState key_up_st = {0}, key_dn_st = {0};

/**
  * @brief 采样一个按键并做消抖，返回稳定后的状态（1 = 按下）
  * @note  这是“延时二次确认”的无阻塞版本：不占用 CPU 等待，
  *        抖动期间计数一直被清零，凑不满 KEY_STABLE_CNT 就不会产生动作。
  */
static uint8_t Key_Filter(KeyState *k, uint8_t raw)
{
  if(HAL_GetTick() - k->scan_tick < KEY_SCAN_MS)
  {
    return k->stable;               /* 还没到采样时刻，沿用上一次的结论 */
  }
  k->scan_tick = HAL_GetTick();

  if(raw == k->raw)                 /* 与上次采样相同：计数加一 */
  {
    if(k->cnt < 255) k->cnt++;
  }
  else                              /* 变了：从 1 重新数 */
  {
    k->raw = raw;
    k->cnt = 1;
  }

  if(k->cnt >= KEY_STABLE_CNT)      /* 连续稳定的次数够了，才承认这次变化 */
  {
    k->stable = raw;
  }

  return k->stable;
}

/**
  * @brief 两个按键扫描，20ms 稳定确认，一次按下只动作一次
  */
static void KEY_Scan(void)
{
  static uint8_t key_init = 0;

  uint8_t k_up_raw = KEY_PRESSED(HAL_GPIO_ReadPin(KEY_UP_GPIO_Port, KEY_UP_Pin));
  uint8_t k_dn_raw = KEY_PRESSED(HAL_GPIO_ReadPin(KEY_DN_GPIO_Port, KEY_DN_Pin));

  uint8_t up = Key_Filter(&key_up_st, k_up_raw);
  uint8_t dn = Key_Filter(&key_dn_st, k_dn_raw);

  /* 第一轮只建立基准：上电时手要是正按着，不能算“按了一次” */
  if(!key_init)
  {
    key_up_st.armed = k_up_raw ? 0 : 1;
    key_dn_st.armed = k_dn_raw ? 0 : 1;
    key_init = 1;
    return;
  }

  /* PA1：+15°。只在“由松开变成按下”的那一次动作，按住不放不再重复 */
  if(up)
  {
    if(key_up_st.armed)
    {
      key_up_st.armed = 0;
      manual_mode = 1;
      float a = target_angle + KEY_STEP_DEG;
      if(a > 180.0f) a = 180.0f;
      Servo_Apply(a);
#if SHOW_DEBUG
      key_fire_cnt++;
#endif
    }
  }
  else
  {
    key_up_st.armed = 1;            /* 松手了，允许下一次按下 */
  }

  /* PA2：-15°，逻辑同上 */
  if(dn)
  {
    if(key_dn_st.armed)
    {
      key_dn_st.armed = 0;
      manual_mode = 1;
      float a = target_angle - KEY_STEP_DEG;
      if(a < 0.0f) a = 0.0f;
      Servo_Apply(a);
#if SHOW_DEBUG
      key_fire_cnt++;
#endif
    }
  }
  else
  {
    key_dn_st.armed = 1;
  }
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* MCU 与系统时钟 */
  HAL_Init();
  SystemClock_Config();

  /* 外设初始化 */
  MX_GPIO_Init();
  MX_USART1_UART_Init();
  OLED_Init();
  Servo_Init();                 /* 内含 HAL_TIM_PWM_Start */

  /* 上电直接到序列首点 0°，停满 1 秒后再走 45°。
   * 这样眼睛看到的正好是 0→45→90→135→180 五步，不多出“回中位”那两下 90°。 */
  Servo_Apply(SEQ[0]);
  seq_step = 1;                 /* 第 0 点刚刚已经做过，下次从 45° 开始 */
  seq_tick = HAL_GetTick();
  led_tick = HAL_GetTick();

#if CALIB_MODE
  /* 标定模式：CCR 从 500 每 400ms 加 100，直到 2500，观察舵机从最左到最右的实际行程 */
  {
    uint16_t ccr_cal = 500;
    uint32_t t_cal   = HAL_GetTick();
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, ccr_cal);
    printf("CALIB start CCR=%4d\r\n", ccr_cal);
    while (1)
    {
      if(HAL_GetTick() - t_cal >= 400)
      {
        t_cal = HAL_GetTick();
        if(ccr_cal < 2500) ccr_cal += 100;
        __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, ccr_cal);
        OLED_ShowString(1, 1, "CALIB   ");
        OLED_ShowString(2, 1, "CCR :");
        OLED_ShowNum(2, 6, ccr_cal, 4);
        printf("CALIB CCR=%4d\r\n", ccr_cal);
      }
    }
  }
#endif

  /* Infinite loop */
  while (1)
  {
    KEY_Scan();                 /* 进阶 A：手动 ±15° */

  /* 必做序列：每点停 SEQ_DWELL_MS，走完就停在 180° */
    if(!manual_mode && seq_step < 5 && (HAL_GetTick() - seq_tick >= SEQ_DWELL_MS))
    {
      Servo_Apply(SEQ[seq_step]);   /* 内部会重置 seq_tick，计时从这一刻算 */
      seq_step++;
    }

#if SHOW_DEBUG
    /* 第 4 行每 100ms 刷一次：直接看出按键有没有被识别、本步过了多久 */
    if(HAL_GetTick() - dbg_tick >= 100)
    {
      dbg_tick = HAL_GetTick();
      OLED_ShowDebug(
        KEY_PRESSED(HAL_GPIO_ReadPin(KEY_UP_GPIO_Port, KEY_UP_Pin)),
        KEY_PRESSED(HAL_GPIO_ReadPin(KEY_DN_GPIO_Port, KEY_DN_Pin)));
    }
#endif

    /* PC13 心跳灯，500ms 翻转一次：灯在闪说明程序没卡死 */
    if(HAL_GetTick() - led_tick >= 500)
    {
      led_tick = HAL_GetTick();
      HAL_GPIO_TogglePin(LED_BOARD_GPIO_Port, LED_BOARD_Pin);
    }
  }
}

/**
  * @brief System Clock Configuration  HSE 8MHz -> PLL x9 -> 72MHz
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief 初始化出错时死等，方便排查
  */
void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
}

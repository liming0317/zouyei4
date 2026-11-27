# 第四次培训综合作业：TIM2 PWM 驱动 SG90 舵机

- **姓名**：李豪博
- **学号**：20263001726
- **开发板**：STM32F103C8T6 最小系统板
- **工具链**：CubeMX + CLion（arm-none-eabi-gcc）+ ST-Link（OpenOCD 烧录）

> 全部参数取值、PSC/ARR 推导、脉宽两端为什么取 500/2500 µs，见根目录 **《参数表.md》**。本文件是工程说明与验收对照。

---

## 一、完成的功能

**必做**

- TIM2_CH1（PA0）输出 50 Hz PWM，周期 20 ms，脉宽 0.5–2.5 ms
- 序列按 **0° → 45° → 90° → 135° → 180°** 依次转动，每点停 1 秒，走完停在 180°
- OLED 固定三行显示 `Target / CCR / Pulse`
- 串口（USART1，115200 8N1）同步打印同样内容

**进阶 A**

- PA1 每按一次 **+15°**，PA2 每按一次 **−15°**，范围限幅 0–180°
- 一次按下只走一步，按住不放不连续转；20 ms 稳定确认消抖

**附加**

- PC13 心跳灯 500 ms 翻转，指示程序未卡死
- OLED 第 4 行调试信息（`K:上键/下键  N:累计触发次数`），可用 `#define SHOW_DEBUG 0` 关掉
- 全程用 `HAL_GetTick()` 计时，不用 `HAL_Delay` 阻塞主循环

## 二、硬件接线

| 器件 | 接到 | 说明 |
|---|---|---|
| 舵机橙线（信号） | **PA0**（TIM2_CH1） | 50 Hz PWM 输出 |
| 舵机红线（VCC） | 独立 5 V（≥1 A） | 不能从开发板取电，SG90 堵转约 700 mA |
| 舵机棕线（GND） | 独立电源 GND，**并与开发板 GND 相连** | 不共地则信号无法识别 |
| OLED SCL | **PB8** | 软件 IIC |
| OLED SDA | **PB9** | 软件 IIC |
| CH340 TX | **PA10**（USART1_RX） | 交叉接 |
| CH340 RX | **PA9**（USART1_TX） | 交叉接 |
| 按键 1 | **PA1**，另一端接 GND | 上拉输入，按下为低 |
| 按键 2 | **PA2**，另一端接 GND | 上拉输入，按下为低 |
| 板载 LED | **PC13** | 低电平点亮，500 ms 翻转 |

PA13/PA14 保留给 SWD 下载；PB8/PB9 用 GPIO 推挽输出跑软件 IIC，不占用硬件 I2C1。

## 三、关键参数速查

| 参数 | 取值 |
|---|---|
| 系统时钟 | 72 MHz（HSE 8 MHz × 9） |
| TIM2 计数时钟 | 72 MHz（APB1 ÷2 后，定时器时钟自动 ×2） |
| PSC | 71（→ 1 个计数 = 1 µs） |
| ARR | 19999（→ 20000 µs = 20 ms = 50 Hz） |
| CCR 范围 | 500 ~ 2500（即 0.5 ~ 2.5 ms） |
| 角度映射 | \( \mathrm{CCR} = 500 + \dfrac{2000}{180}\,\theta \) |
| 0/45/90/135/180° | 500 / 1000 / 1500 / 2000 / 2500 |
| 按键步长 | 15°/次，0–180° 共 12 次走满 |

完整推导（含 \(PSC\)、\(ARR\) 两个公式和两端脉宽的取舍理由）在 **《参数表.md》**。

## 四、显示与串口格式

OLED 四行（第 4 行为调试行，可关）：

```
Target:180deg
CCR   :2500
Pulse :2.500ms
K:0/0 N:000
```

串口输出：

```
Target=180  CCR=2500  Pulse=2.500ms
```

`K:x/x` 是两个按键的实时电平（1 = 按下），`N` 是按键累计触发次数，用来现场确认“按一次只算一次”。

串口截图放在 `docs/serial.png`（待补）。

## 五、运行逻辑

1. 上电：`Servo_Init()` 先给 1.5 ms 中位，随后 `main` 直接定位到序列首点 **0°**
2. 序列：每 1 秒推进一格 `45 → 90 → 135 → 180`，共 4 次 45° 转动，最后停在 180°
3. 手动：任意按键按下即进入手动模式（`manual_mode = 1`），自动序列停止，之后只由按键 ±15° 控制
4. 计时：序列推进靠 `HAL_GetTick()` 差值判断，动作后重置计时基准，每点停留都是完整 1 秒

按键消抖（代码位置 `Core/Src/main.c` 的 `KEY_Scan()` / `Key_Filter()`）：

- 每 5 ms 采样一次引脚，**连续 4 次（20 ms）采到同一电平**才承认电平变化；抖动期间计数被清零，凑不满就无动作 → 一次按下只有一次 15°
- 按下稳定后动作一次，**必须松手再按**才走下一步，按住不放不连发
- 全程非阻塞，不影响序列计时与 OLED 刷新

## 六、目录结构

```
Core/
  Inc/    main.h  gpio.h  usart.h  servo.h  OLED.h  OLED_Font.h  stm32f1xx_hal_conf.h
  Src/    main.c  servo.c  gpio.c  usart.c  OLED.c  stm32f1xx_it.c  ...
  Startup/ startup_stm32f103c8tx.s
Drivers/  STM32F1xx_HAL_Driver + CMSIS
CMakeLists.txt
STM32F103C8TX_FLASH.ld
servo_work.ioc        # CubeMX 工程（引脚、时钟、定时器参数与代码一致）
stlink_stm32f1.cfg    # OpenOCD 烧录配置（ST-Link + STM32F1）
flash.bat             # 一键编译 + 烧录
参数表.md             # 参数推导与取值依据
README.md
```

`servo_work.ioc` 与代码保持一致：TIM2_CH1 → PA0，PSC = 71 / Period = 19999，USART1 115200，PA1/PA2 上拉输入，PB8/PB9 为 GPIO 输出，PA13/PA14 为 SWD。

## 七、编译与烧录

- **CLion**：打开目录，选 `CMakeLists.txt`，工具链用 arm-none-eabi-gcc，直接 Build
- **命令行 / 双击**：双击 `flash.bat`，内部先 cmake 编译，再用 OpenOCD 把 `servo_work.hex` 写进板子

> CLion 的“运行/调试”按钮会把 `.elf` 当本机程序执行，必然报错，请用上面的编译 + 烧录方式。

## 八、参考资料

- OLED 驱动与字库：江协科技 OLED 开源驱动，引脚改为 PB8（SCL）/ PB9（SDA）
- HAL 库与工程模板：STMicroelectronics STM32Cube FW_F1 V1.8.7
- 引脚分配与作业要求：《南海鲨电控第四次培训_自学引导文档》第 9 课

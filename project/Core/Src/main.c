/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum { ST_NORMAL = 0, ST_SUSPECT, ST_ALERT } state_t;
typedef enum { DET_WATCH = 0, DET_SETTLE } det_t;

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* ---------------- Tunable settings: tune these while testing ---------------- */
#define SAMPLE_MS        10      /* sensor sampling period (100 Hz)                  */
#define GYRO_TH_DPS      250     /* "fast rotation" threshold, deg/s                 */
#define IMPACT_TH_MG     2500    /* impact threshold on total acceleration, milli-g  */
#define KY_HITS_TH       3       /* this many KY-002 hits within KY_WINDOW_MS = burst */
#define KY_WINDOW_MS     500
#define KY_DEBOUNCE_MS   20      /* the spring bounces: ignore edges closer than this */
#define ROT_WINDOW_MS    1000    /* impact must come within this time of fast rotation */
#define SETTLE_MAX_MS    4000    /* after impact the body must become still within this */
#define STILL_MS         1500    /* ...and stay still this long                        */
#define STILL_ACC_MG     200     /* still: total acceleration within 1 g +/- this      */
#define STILL_GYRO_DPS   40      /* still: rotation rate below this                    */
#define COUNTDOWN_MS     10000   /* time the elder has to press "I'm OK"               */
#define HEARTBEAT_MS     1000    /* HB line to the ESP32                               */
#define TELEMETRY_MS     200     /* console status line, 0 = off                       */
#define TEL_SEND_MS      1000    /* TEL line (peak values) to the ESP32, 0 = off      */

#define MPU_ADDR         (0x68 << 1)
#define KY_WIN_SAMPLES   (KY_WINDOW_MS / SAMPLE_MS)
#define HIST_N           100

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c1;

UART_HandleTypeDef huart2;
UART_HandleTypeDef huart6;

/* USER CODE BEGIN PV */
static state_t state = ST_NORMAL;
static const char *state_names[] = {"NORMAL", "SUSPECT", "ALERT"};
static uint32_t t_state = 0;

static volatile uint32_t ky_hits = 0;       /* KY-002 hits, counted in the EXTI0 interrupt */
static volatile uint32_t ky_last_tick = 0;
static uint32_t hist[HIST_N];               /* ky_hits sampled every SAMPLE_MS */
static uint32_t hist_idx = 0;

static uint8_t  mpu_ok = 0;
static int32_t  last_a2 = 0, last_g2 = 0;   /* for the console line */
static uint32_t last_win = 0;
static int32_t  peak_a2 = 0, peak_g2 = 0;   /* peaks since the last TEL line */
static uint32_t tel_hits_prev = 0;

static det_t    det_phase = DET_WATCH;
static uint32_t t_rot = 0, t_imp = 0, still_ms = 0;
static uint8_t  rot_valid = 0;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_I2C1_Init(void);
static void MX_USART6_UART_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
int __io_putchar(int ch) {                  /* printf() goes out on USART2 (ST-Link COM port) */
  HAL_UART_Transmit(&huart2, (uint8_t*)&ch, 1, HAL_MAX_DELAY);
  return ch;
}

static uint32_t isqrt32(uint32_t x) {       /* integer square root (no libm needed) */
  uint32_t r = 0, bit = 1u << 30;
  while (bit > x) bit >>= 2;
  while (bit) {
    if (x >= r + bit) { x -= r + bit; r = (r >> 1) + bit; }
    else r >>= 1;
    bit >>= 2;
  }
  return r;
}

/* ---- one text line to the ESP32 on USART6, echoed on the console ---- */
static void send_raw(const char *s) {          /* to the ESP32 only, no console echo */
  HAL_UART_Transmit(&huart6, (uint8_t*)s, strlen(s), 50);
  HAL_UART_Transmit(&huart6, (uint8_t*)"\n", 1, 50);
}
static void send_line(const char *s) {         /* to the ESP32, echoed on the console */
  send_raw(s);
  printf("[%lu] -> %s\r\n", (unsigned long)HAL_GetTick(), s);
}

/* ---- MPU6050 ---- */
static int mpu_write(uint8_t reg, uint8_t val) {
  return HAL_I2C_Mem_Write(&hi2c1, MPU_ADDR, reg, 1, &val, 1, 20) == HAL_OK ? 0 : -1;
}

static int mpu_init(void) {
  uint8_t who = 0;
  if (HAL_I2C_Mem_Read(&hi2c1, MPU_ADDR, 0x75, 1, &who, 1, 50) != HAL_OK) {
    printf("MPU6050: no response (check SCL=PB8, SDA=PB9, 3V3, GND)\r\n");
    return -1;
  }
  printf("MPU6050 WHO_AM_I = 0x%02X\r\n", who);
  if (mpu_write(0x6B, 0x00)) return -1;     /* wake up */
  HAL_Delay(10);
  mpu_write(0x1A, 0x02);                    /* low-pass filter ~94 Hz */
  mpu_write(0x1B, 0x08);                    /* gyro  +-500 deg/s : 65.5 LSB per deg/s */
  mpu_write(0x1C, 0x10);                    /* accel +-8 g       : 4096 LSB per g     */
  return 0;
}

/* a2 = |accel|^2 in mg^2, g2 = |gyro|^2 in (deg/s)^2 */
static int mpu_read(int32_t *a2, int32_t *g2) {
  uint8_t b[14];
  if (HAL_I2C_Mem_Read(&hi2c1, MPU_ADDR, 0x3B, 1, b, 14, 20) != HAL_OK) return -1;
  int32_t ax = (int16_t)((b[0]  << 8) | b[1])  * 125 / 512;   /* raw -> mg  */
  int32_t ay = (int16_t)((b[2]  << 8) | b[3])  * 125 / 512;
  int32_t az = (int16_t)((b[4]  << 8) | b[5])  * 125 / 512;
  int32_t gx = (int16_t)((b[8]  << 8) | b[9])  * 2 / 131;     /* raw -> dps */
  int32_t gy = (int16_t)((b[10] << 8) | b[11]) * 2 / 131;
  int32_t gz = (int16_t)((b[12] << 8) | b[13]) * 2 / 131;
  *a2 = ax * ax + ay * ay + az * az;
  *g2 = gx * gx + gy * gy + gz * gz;
  return 0;
}

/* ---- fall detector: fast rotation -> impact -> stillness ---- */
static void detector_reset(void) {
  det_phase = DET_WATCH;
  rot_valid = 0;
  still_ms = 0;
}

/* returns 1 when a fall is suspected */
static int detector_step(uint32_t now, int32_t a2, int32_t g2, uint32_t hits) {
  if (g2 > GYRO_TH_DPS * GYRO_TH_DPS) { t_rot = now; rot_valid = 1; }

  if (det_phase == DET_WATCH) {
    int impact = (a2 > IMPACT_TH_MG * IMPACT_TH_MG) || (hits >= KY_HITS_TH);
    if (impact && rot_valid && (now - t_rot) <= ROT_WINDOW_MS) {
      det_phase = DET_SETTLE;
      t_imp = now;
      still_ms = 0;
      printf("[%lu] [detect] rotation + impact (|a|=%ld mg, ky hits=%lu), waiting for stillness\r\n",
             (unsigned long)now, (long)isqrt32((uint32_t)a2), (unsigned long)hits);
    }
  } else {
    int still = (a2 > (1000 - STILL_ACC_MG) * (1000 - STILL_ACC_MG)) &&
                (a2 < (1000 + STILL_ACC_MG) * (1000 + STILL_ACC_MG)) &&
                (g2 < STILL_GYRO_DPS * STILL_GYRO_DPS);
    if (still) still_ms += SAMPLE_MS; else still_ms = 0;
    if (still_ms >= STILL_MS) { detector_reset(); return 1; }
    if ((now - t_imp) > SETTLE_MAX_MS) {
      detector_reset();
      printf("[%lu] [detect] never became still -> ignored\r\n", (unsigned long)now);
    }
  }
  return 0;
}

static void enter_state(state_t s, uint32_t now) {
  state = s;
  t_state = now;
  if (s == ST_NORMAL) detector_reset();
  printf("[%lu] == state: %s ==\r\n", (unsigned long)now, state_names[s]);
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART2_UART_Init();
  MX_I2C1_Init();
  MX_USART6_UART_Init();
  /* USER CODE BEGIN 2 */
  setvbuf(stdout, NULL, _IONBF, 0);
  printf("\r\n=== Elder fall detector ===\r\n");
  printf("KY-004 = I'm OK | B1 (blue) = simulate a fall | LD2: slow=normal, fast=countdown, on=alert\r\n");
  mpu_ok = (mpu_init() == 0);
  for (int i = 0; i < HIST_N; i++) hist[i] = ky_hits;
  send_line("EVT,BOOT");

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  uint32_t t_sample = 0, t_led = 0, t_hb = 0, t_tel = 0, t_tel_send = 0, t_mpu_retry = 0;
  GPIO_PinState k_last = GPIO_PIN_SET, b_last = GPIO_PIN_SET;   /* both buttons: pressed = LOW */
  uint32_t k_t = 0, b_t = 0;
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    uint32_t now = HAL_GetTick();
    int ok_pressed = 0, test_pressed = 0, fall = 0;

    /* ---- buttons: KY-004 on PA10 ("I'm OK"), B1 on PC13 (simulate a fall) ---- */
    GPIO_PinState k = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_10);
    if (k_last == GPIO_PIN_SET && k == GPIO_PIN_RESET && (now - k_t) > 50) { ok_pressed = 1; k_t = now; }
    k_last = k;
    GPIO_PinState b = HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin);
    if (b_last == GPIO_PIN_SET && b == GPIO_PIN_RESET && (now - b_t) > 50) { test_pressed = 1; b_t = now; }
    b_last = b;

    /* ---- sensors: 100 Hz ---- */
    if ((now - t_sample) >= SAMPLE_MS) {
      t_sample = now;
      if (!mpu_ok) {
        if ((now - t_mpu_retry) >= 1000) { t_mpu_retry = now; mpu_ok = (mpu_init() == 0); }
      } else {
        int32_t a2, g2;
        if (mpu_read(&a2, &g2) == 0) {
          uint32_t hits = ky_hits;
          last_win = hits - hist[(hist_idx + HIST_N - KY_WIN_SAMPLES) % HIST_N];
          hist[hist_idx] = hits;
          hist_idx = (hist_idx + 1) % HIST_N;
          last_a2 = a2; last_g2 = g2;
          if (a2 > peak_a2) peak_a2 = a2;
          if (g2 > peak_g2) peak_g2 = g2;
          if (state == ST_NORMAL && detector_step(now, a2, g2, last_win)) fall = 1;
        }
      }
    }

    /* ---- state machine ---- */
    switch (state) {
    case ST_NORMAL:
      if (fall || test_pressed) { enter_state(ST_SUSPECT, now); send_line("EVT,SUSPECT"); }
      else if (ok_pressed)      { send_line("EVT,CHECKIN"); }
      break;
    case ST_SUSPECT:
      if (ok_pressed)                          { enter_state(ST_NORMAL, now); send_line("EVT,OK"); }
      else if ((now - t_state) >= COUNTDOWN_MS) { enter_state(ST_ALERT, now);  send_line("EVT,FALL"); }
      break;
    case ST_ALERT:
      if (ok_pressed) { enter_state(ST_NORMAL, now); send_line("EVT,OK"); }
      break;
    }

    /* ---- LED (LD2): slow blink = normal, fast blink = countdown, solid = alert ---- */
    if (state == ST_ALERT) {
      HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_SET);
    } else {
      uint32_t period = (state == ST_NORMAL) ? 500 : 100;
      if ((now - t_led) >= period) { t_led = now; HAL_GPIO_TogglePin(LD2_GPIO_Port, LD2_Pin); }
    }

    /* ---- heartbeat to the ESP32 ---- */
    if ((now - t_hb) >= HEARTBEAT_MS) {
      char hb[40];
      t_hb = now;
      snprintf(hb, sizeof hb, "HB,%s,%lu", state_names[state], (unsigned long)(now / 1000));
      send_line(hb);
    }

#if TEL_SEND_MS
    /* ---- sensor values to the ESP32: peaks since the last TEL line ---- */
    if ((now - t_tel_send) >= TEL_SEND_MS) {
      char tl[40];
      t_tel_send = now;
      snprintf(tl, sizeof tl, "TEL,%lu,%lu,%lu",
               (unsigned long)isqrt32((uint32_t)peak_a2), (unsigned long)isqrt32((uint32_t)peak_g2),
               (unsigned long)(ky_hits - tel_hits_prev));
      tel_hits_prev = ky_hits;
      peak_a2 = 0; peak_g2 = 0;
      send_raw(tl);
    }
#endif

#if TELEMETRY_MS
    if ((now - t_tel) >= TELEMETRY_MS) {
      t_tel = now;
      printf("[%s] |a|=%ld mg  |g|=%ld dps  ky(500ms)=%lu\r\n", state_names[state],
             (long)isqrt32((uint32_t)last_a2), (long)isqrt32((uint32_t)last_g2), (unsigned long)last_win);
    }
#endif
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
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
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief USART6 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART6_UART_Init(void)
{

  /* USER CODE BEGIN USART6_Init 0 */

  /* USER CODE END USART6_Init 0 */

  /* USER CODE BEGIN USART6_Init 1 */

  /* USER CODE END USART6_Init 1 */
  huart6.Instance = USART6;
  huart6.Init.BaudRate = 115200;
  huart6.Init.WordLength = UART_WORDLENGTH_8B;
  huart6.Init.StopBits = UART_STOPBITS_1;
  huart6.Init.Parity = UART_PARITY_NONE;
  huart6.Init.Mode = UART_MODE_TX_RX;
  huart6.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart6.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart6) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART6_Init 2 */

  /* USER CODE END USART6_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : PA0 */
  GPIO_InitStruct.Pin = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING_FALLING;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : PA10 */
  GPIO_InitStruct.Pin = GPIO_PIN_10;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* EXTI interrupt init*/
  HAL_NVIC_SetPriority(EXTI0_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(EXTI0_IRQn);

  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
/* KY-002 vibration sensor on PA0 (EXTI0). B1's interrupt also lands here and is ignored. */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
  if (GPIO_Pin == GPIO_PIN_0) {
    uint32_t now = HAL_GetTick();
    if ((now - ky_last_tick) >= KY_DEBOUNCE_MS) { ky_hits++; ky_last_tick = now; }
  }
}

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */

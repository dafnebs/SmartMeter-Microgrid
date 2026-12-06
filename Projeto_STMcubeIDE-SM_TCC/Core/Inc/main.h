/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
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

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define MOS_JCZ_Pin GPIO_PIN_0
#define MOS_JCZ_GPIO_Port GPIOA
#define ADC_BAT_Pin GPIO_PIN_1
#define ADC_BAT_GPIO_Port GPIOA
#define ADC_VE_Pin GPIO_PIN_2
#define ADC_VE_GPIO_Port GPIOA
#define MOS_Lux_int_Pin GPIO_PIN_3
#define MOS_Lux_int_GPIO_Port GPIOA
#define MOS_Iout_car_Pin GPIO_PIN_4
#define MOS_Iout_car_GPIO_Port GPIOA
#define MOS_Iin_car_Pin GPIO_PIN_5
#define MOS_Iin_car_GPIO_Port GPIOA
#define MOS_Iwnd_Pin GPIO_PIN_6
#define MOS_Iwnd_GPIO_Port GPIOA
#define MOS_Isol_Pin GPIO_PIN_7
#define MOS_Isol_GPIO_Port GPIOA
#define MOS_Iin_bat_Pin GPIO_PIN_0
#define MOS_Iin_bat_GPIO_Port GPIOB
#define MOS_Iout_bat_Pin GPIO_PIN_1
#define MOS_Iout_bat_GPIO_Port GPIOB
#define MOS_Is_Pin GPIO_PIN_2
#define MOS_Is_GPIO_Port GPIOB
#define DISP_A0_Pin GPIO_PIN_12
#define DISP_A0_GPIO_Port GPIOB
#define DISP_CS_Pin GPIO_PIN_14
#define DISP_CS_GPIO_Port GPIOB
#define MOS_Lux_ext_Pin GPIO_PIN_11
#define MOS_Lux_ext_GPIO_Port GPIOA
#define MOS_Lux_jcz_Pin GPIO_PIN_12
#define MOS_Lux_jcz_GPIO_Port GPIOA
#define BTN_TELA_Pin GPIO_PIN_15
#define BTN_TELA_GPIO_Port GPIOA
#define BTN_TELA_EXTI_IRQn EXTI15_10_IRQn
#define MOS_Lux_park_Pin GPIO_PIN_5
#define MOS_Lux_park_GPIO_Port GPIOB
#define KEY_IP5310_Pin GPIO_PIN_9
#define KEY_IP5310_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */

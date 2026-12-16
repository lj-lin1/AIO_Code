/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file    rtc.c
 * @brief   This file provides code for the configuration
 *          of the RTC instances.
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
#include "rtc.h"

/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

RTC_HandleTypeDef hrtc;

/* RTC init function */
void MX_RTC_Init(void)
{

    /* USER CODE BEGIN RTC_Init 0 */

    /* USER CODE END RTC_Init 0 */

    /* USER CODE BEGIN RTC_Init 1 */
    RTC_TimeTypeDef sTime = {0};
    RTC_DateTypeDef sDate = {0};
    /* USER CODE END RTC_Init 1 */

    /** Initialize RTC Only
     */
    hrtc.Instance = RTC;
    hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
    hrtc.Init.AsynchPrediv = 127;
    hrtc.Init.SynchPrediv = 255;
    hrtc.Init.OutPut = RTC_OUTPUT_DISABLE;
    hrtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
    hrtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
    if (HAL_RTC_Init(&hrtc) != HAL_OK)
    {
        Error_Handler();
    }
    /* USER CODE BEGIN RTC_Init 2 */
    sTime.Hours = 0x0;
    sTime.Minutes = 0x0;
    sTime.Seconds = 0x0;
    sTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
    sTime.StoreOperation = RTC_STOREOPERATION_RESET;
    if (HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BCD) != HAL_OK)
    {
        Error_Handler();
    }
    sDate.WeekDay = RTC_WEEKDAY_MONDAY;
    sDate.Month = RTC_MONTH_JANUARY;
    sDate.Date = 0x1;
    sDate.Year = 0x0;

    if (HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BCD) != HAL_OK)
    {
        Error_Handler();
    }
    /* USER CODE END RTC_Init 2 */
}

void HAL_RTC_MspInit(RTC_HandleTypeDef *rtcHandle)
{

    RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};
    if (rtcHandle->Instance == RTC)
    {
        /* USER CODE BEGIN RTC_MspInit 0 */

        /* USER CODE END RTC_MspInit 0 */

        /** Initializes the peripherals clock
         */
        PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_RTC;
        PeriphClkInitStruct.RTCClockSelection = RCC_RTCCLKSOURCE_LSI;
        if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct) != HAL_OK)
        {
            Error_Handler();
        }

        /* RTC clock enable */
        __HAL_RCC_RTC_ENABLE();
        /* USER CODE BEGIN RTC_MspInit 1 */

        /* USER CODE END RTC_MspInit 1 */
    }
}

void HAL_RTC_MspDeInit(RTC_HandleTypeDef *rtcHandle)
{

    if (rtcHandle->Instance == RTC)
    {
        /* USER CODE BEGIN RTC_MspDeInit 0 */

        /* USER CODE END RTC_MspDeInit 0 */
        /* Peripheral clock disable */
        __HAL_RCC_RTC_DISABLE();
        /* USER CODE BEGIN RTC_MspDeInit 1 */

        /* USER CODE END RTC_MspDeInit 1 */
    }
}

/* USER CODE BEGIN 1 */
static uint8_t is_leap(uint16_t year)
{
    return ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
}

static const uint8_t days_in_month[] =
    {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

uint32_t DateTime_To_Unix(uint16_t year, uint8_t month, uint8_t day,
                          uint8_t hour, uint8_t min, uint8_t sec)
{
    uint32_t days = 0;

    // 年累加（从1970开始）
    for (uint16_t y = 1970; y < year; y++)
    {
        days += is_leap(y) ? 366 : 365;
    }

    // 月累加
    for (uint8_t m = 1; m < month; m++)
    {
        days += days_in_month[m - 1];
        if (m == 2 && is_leap(year))
            days += 1;
    }

    // 日
    days += (day - 1);

    return days * 86400 + hour * 3600 + min * 60 + sec;
}

void Unix_To_DateTime(uint32_t timestamp,
                      uint16_t *year, uint8_t *month, uint8_t *day,
                      uint8_t *hour, uint8_t *min, uint8_t *sec)
{
    uint32_t days = timestamp / 86400;
    uint32_t rem = timestamp % 86400;

    *hour = rem / 3600;
    rem %= 3600;
    *min = rem / 60;
    *sec = rem % 60;

    *year = 1970;

    while (1)
    {
        uint16_t dy = is_leap(*year) ? 366 : 365;
        if (days >= dy)
        {
            days -= dy;
            (*year)++;
        }
        else
            break;
    }

    *month = 1;
    while (1)
    {
        uint8_t dm = days_in_month[*month - 1];
        if (*month == 2 && is_leap(*year))
            dm++;

        if (days >= dm)
        {
            days -= dm;
            (*month)++;
        }
        else
            break;
    }

    *day = days + 1;
}

void RTC_SetUnixTime(uint32_t timestamp)
{
    RTC_TimeTypeDef sTime;
    RTC_DateTypeDef sDate;

    uint16_t year;
    uint8_t month, day, hour, min, sec;

    Unix_To_DateTime(timestamp, &year, &month, &day, &hour, &min, &sec);

    sTime.Hours = hour;
    sTime.Minutes = min;
    sTime.Seconds = sec;

    HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BIN);

    sDate.Year = year - 2000; // HAL: 2000起算
    sDate.Month = month;
    sDate.Date = day;
    sDate.WeekDay = RTC_WEEKDAY_MONDAY; // 可忽略

    HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BIN);
}

uint32_t RTC_GetUnixTime(void)
{
    RTC_TimeTypeDef sTime;
    RTC_DateTypeDef sDate;

    HAL_RTC_GetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc, &sDate, RTC_FORMAT_BIN); // 必须在Time之后读！

    uint16_t year = sDate.Year + 2000;
    uint8_t month = sDate.Month;
    uint8_t day = sDate.Date;

    return DateTime_To_Unix(year, month, day,
                            sTime.Hours,
                            sTime.Minutes,
                            sTime.Seconds);
}

uint64_t RTC_GetUnixTimeMs(void)
{
    RTC_TimeTypeDef sTime;
    RTC_DateTypeDef sDate;

    uint32_t tick1, tick2;
    uint32_t ms;

    uint32_t unix_sec;

    do
    {
        tick1 = HAL_GetTick();

        HAL_RTC_GetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
        HAL_RTC_GetDate(&hrtc, &sDate, RTC_FORMAT_BIN);

        tick2 = HAL_GetTick();

    } while (tick2 != tick1);

    ms = tick1 % 1000;

    unix_sec = DateTime_To_Unix(
        sDate.Year + 2000,
        sDate.Month,
        sDate.Date,
        sTime.Hours,
        sTime.Minutes,
        sTime.Seconds);

    return ((uint64_t)unix_sec * 1000ULL) + ms;
}
/* USER CODE END 1 */

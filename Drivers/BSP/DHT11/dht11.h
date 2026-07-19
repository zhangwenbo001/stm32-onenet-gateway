/**
 ****************************************************************************************************
 * @file        dht11.h
 * @version     V1.0
 * @date        2026-06-13
 * @brief       DHT11 数字温湿度传感器驱动 — 头文件
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6)
 * 库       : STM32F1xx HAL 库
 * 传感器   : DHT11 数字温湿度传感器 (单总线接口 — PG11)
 *
 * 引脚定义:
 *   DHT11_DATA_PORT = GPIOG
 *   DHT11_DATA_PIN  = GPIO_PIN_11
 *   外部上拉 4.7kΩ 至 VCC (3.3V)
 *
 * 函数接口:
 *   DHT11_Init()          — 初始化 GPIO，检测传感器存在，返回 1=成功/0=失败
 *   DHT11_ReadData(&t,&h) — 读取温湿度，t=温度(°C), h=湿度(%RH), 返回 1=成功
 *   DHT11_GetRawData()    — 获取原始 5 字节数据指针 (调试用)
 *
 * 调用频率限制:
 *   DHT11_ReadData() 调用间隔必须 >= 1 秒
 *
 ****************************************************************************************************
 */

#ifndef __DHT11_H
#define __DHT11_H

#include "stm32f1xx.h"

/*==============================================================================
 * DHT11 引脚定义
 *==============================================================================*/

#define DHT11_DATA_PORT         GPIOG
#define DHT11_DATA_PIN          GPIO_PIN_11
#define DHT11_DATA_CLK_EN()     __HAL_RCC_GPIOG_CLK_ENABLE()

/*==============================================================================
 * 引脚电平操控宏
 *==============================================================================*/

#define DHT11_DATA_HIGH()       HAL_GPIO_WritePin(DHT11_DATA_PORT, DHT11_DATA_PIN, GPIO_PIN_SET)
#define DHT11_DATA_LOW()        HAL_GPIO_WritePin(DHT11_DATA_PORT, DHT11_DATA_PIN, GPIO_PIN_RESET)
#define DHT11_DATA_READ()       HAL_GPIO_ReadPin(DHT11_DATA_PORT, DHT11_DATA_PIN)

/*==============================================================================
 * 函数声明
 *==============================================================================*/

uint8_t DHT11_Init(void);
uint8_t DHT11_ReadData(uint8_t *temperature, uint8_t *humidity);
uint8_t *DHT11_GetRawData(void);

#endif /* __DHT11_H */

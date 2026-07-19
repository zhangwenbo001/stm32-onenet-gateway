/**
 ****************************************************************************************************
 * @file        esp8266.h
 * @version     V1.0
 * @date        2026-06-16
 * @brief       ESP8266 WiFi 模块 AT 指令驱动 — 头文件
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6)
 * 库       : STM32F1xx HAL 库 + FreeRTOS V10.4+
 * 接口     : USART2 (PA2=TX, PA3=RX), 115200-8-N-1
 * 固件需求 : AirKiss AT 固件 (airkiss_esp_touch_integer_1222.bin)
 *
 * 返回值约定:
 *   ESP8266_OK (0)      — 操作成功
 *   ESP8266_FAIL (1)    — AT 指令返回 ERROR
 *   ESP8266_TIMEOUT (2) — 等待响应超时 (默认 5000ms)
 *
 * 缓冲区:
 *   ESP8266_RX_BUF_SIZE = 512 字节 (可容纳完整 HTTP 响应)
 *
 ****************************************************************************************************
 */

#ifndef __ESP8266_H
#define __ESP8266_H

#include "stm32f1xx.h"
#include <stdint.h>

/*==============================================================================
 * 常量定义
 *==============================================================================*/

#define ESP8266_RX_BUF_SIZE         512
#define ESP8266_DEFAULT_TIMEOUT     5000

/* AT 指令响应码 */
#define ESP8266_OK                  0
#define ESP8266_FAIL                1
#define ESP8266_TIMEOUT             2

/*==============================================================================
 * 函数声明
 *==============================================================================*/

uint8_t  ESP8266_Init(void);
uint8_t  ESP8266_Reset(void);
uint8_t  ESP8266_SetMode(uint8_t mode);
uint8_t  ESP8266_ConnectWiFi(const char *ssid, const char *password);
uint8_t  ESP8266_DisconnectWiFi(void);
uint8_t  ESP8266_GetIP(char *ip_buf, uint8_t buf_len);

uint8_t  ESP8266_TCPConnect(const char *host, uint16_t port);
uint8_t  ESP8266_TCPSend(const uint8_t *data, uint16_t len);
uint8_t  ESP8266_TCPClose(void);

uint8_t  ESP8266_SendCmd(const char *cmd, const char *expect, uint32_t timeout_ms);
void     ESP8266_ClearRxBuf(void);
char    *ESP8266_GetRxBuf(void);

uint8_t  ESP8266_HTTPGet(const char *host, uint16_t port, const char *path, uint32_t timeout_ms);

uint8_t  ESP8266_GetTimePDD(uint8_t *hour, uint8_t *min, uint8_t *sec,
                              uint8_t *year, uint8_t *month, uint8_t *day);
uint8_t  ESP8266_GetTime(uint8_t *hour, uint8_t *min, uint8_t *sec,
                         uint8_t *year, uint8_t *month, uint8_t *day);
uint8_t  ESP8266_GetWeather(char *city, uint8_t city_len,
                            char *desc, uint8_t desc_len, int8_t *temp);

#endif /* __ESP8266_H */

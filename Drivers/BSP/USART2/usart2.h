/**
 ****************************************************************************************************
 * @file        usart2.h
 * @version     V2.0
 * @date        2026-06-21
 * @brief       USART2 驱动 — 头文件 (DMA+IDLE 版, ESP8266 通信)
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6)
 * 库       : STM32F1xx HAL 库 + FreeRTOS V10.4+
 * 接口     : PA2(TX) / PA3(RX), 115200-8-N-1
 * DMA      : DMA1_Ch6, 循环模式, 512 字节缓冲区
 *
 * 核心变量:
 *   g_uart2_handle     — HAL UART 句柄
 *   hdma_usart2_rx     — DMA 接收句柄
 *   g_usart2_dma_buf[] — 512 字节 DMA 循环接收缓冲区
 *   usart2_rx_callback — 上层注册的回调函数指针
 *
 * 调试开关:
 *   USART2_DMA_DEBUG = 0/1 — 开启/关闭 DMA 调试日志 (printf)
 *
 * 变更历史:
 *   V1.0 20260616  首次发布：中断单字节接收
 *   V2.0 20260621  升级为 DMA+IDLE，中断频率大幅降低
 *
 ****************************************************************************************************
 */

#ifndef __USART2_H
#define __USART2_H

#include "stm32f1xx.h"

/*==============================================================================
 * DMA 缓冲区大小
 *==============================================================================*/
#define USART2_DMA_BUF_SIZE   512

/*==============================================================================
 * 调试开关：置 1 开启 DMA 调试日志（通过 USART1 printf 输出），置 0 关闭
 *==============================================================================*/
#define USART2_DMA_DEBUG      0

/*==============================================================================
 * 外部变量
 *==============================================================================*/

extern UART_HandleTypeDef g_uart2_handle;
extern DMA_HandleTypeDef  hdma_usart2_rx;
extern uint8_t            g_uart2_rxdata;
extern uint8_t            g_usart2_dma_buf[USART2_DMA_BUF_SIZE];
extern void              (*usart2_rx_callback)(uint8_t data);

/*==============================================================================
 * 函数声明
 *==============================================================================*/

void     USART2_Init(uint32_t baudrate);
void     USART2_SendChar(uint8_t ch);
void     USART2_SendString(uint8_t *str);
void     USART2_SendData(const uint8_t *data, uint16_t len);
void     USART2_SetRxCallback(void (*callback)(uint8_t data));
void     USART2_IRQHandler(void);

uint16_t USART2_GetRxCount(void);
void     USART2_ConsumeDmaRx(void);

#endif /* __USART2_H */

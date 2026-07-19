/**
 ****************************************************************************************************
 * @file        usart3.h
 * @version     V1.0
 * @date        2026-06-13
 * @brief       USART3 驱动 — 头文件 (HAL 中断单字节接收版)
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6)
 * 库       : STM32F1xx HAL 库
 * 接口     : PB10(TX) / PB11(RX), 9600-8-N-1, 中断接收（单字节）
 * 用途     : 预留扩展串口，当前未分配具体外设
 *
 * 核心变量:
 *   g_uart3_handle      — HAL UART 句柄
 *   g_uart3_rxdata      — HAL 单字节接收缓冲区
 *   usart3_rx_callback  — 上层注册的数据回调函数
 *
 ****************************************************************************************************
 */

#ifndef __USART3_H
#define __USART3_H

#include "stm32f1xx.h"

/*==============================================================================
 * 外部变量
 *==============================================================================*/

extern UART_HandleTypeDef g_uart3_handle;
extern uint8_t            g_uart3_rxdata;
extern void              (*usart3_rx_callback)(uint8_t data);

/*==============================================================================
 * 函数声明
 *==============================================================================*/

void     USART3_Init(uint32_t baudrate);
void     USART3_SendChar(uint8_t ch);
void     USART3_SendString(uint8_t *str);
void     USART3_SetRxCallback(void (*callback)(uint8_t data));
void     USART3_IRQHandler(void);

#endif /* __USART3_H */

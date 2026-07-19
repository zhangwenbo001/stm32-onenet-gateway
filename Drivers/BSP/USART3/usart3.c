/**
 ****************************************************************************************************
 * @file        usart3.c
 * @version     V1.0
 * @date        2026-06-13
 * @brief       USART3 驱动 — HAL 中断单字节接收版
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6, 72MHz)
 * 库       : STM32F1xx HAL 库
 * 接口     : PB10(TX) / PB11(RX), 9600-8-N-1, 中断接收
 * 用途     : 预留扩展串口 (目前未使用)
 *
 * 与 usart.c 的关系:
 *   HAL_UART_MspInit (GPIO/NVIC 初始化) 和 HAL_UART_RxCpltCallback
 *   在 usart.c 中统一实现（已追加 USART3 分支），本文件不再重复定义。
 *
 ****************************************************************************************************
 */

#include "usart3.h"
#include <string.h>

/*----------------------------------------------------------------------------*/
/* 全局变量
 *----------------------------------------------------------------------------*/

UART_HandleTypeDef g_uart3_handle;
uint8_t            g_uart3_rxdata;
void             (*usart3_rx_callback)(uint8_t data) = NULL;

/*==============================================================================
 * USART3 初始化
 *==============================================================================*/

/**
 * @brief  初始化 USART3（PB10=TX, PB11=RX）
 * @param  baudrate : 波特率（如 9600）
 * @note   内部调用 HAL_UART_Init，该函数会触发 HAL_UART_MspInit 初始化 GPIO 和 NVIC
 */
void USART3_Init(uint32_t baudrate)
{
    g_uart3_handle.Instance          = USART3;
    g_uart3_handle.Init.BaudRate     = baudrate;
    g_uart3_handle.Init.WordLength   = UART_WORDLENGTH_8B;
    g_uart3_handle.Init.StopBits     = UART_STOPBITS_1;
    g_uart3_handle.Init.Parity       = UART_PARITY_NONE;
    g_uart3_handle.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    g_uart3_handle.Init.Mode         = UART_MODE_TX_RX;
    HAL_UART_Init(&g_uart3_handle);

    HAL_UART_Receive_IT(&g_uart3_handle, &g_uart3_rxdata, 1);
}

/*==============================================================================
 * 发送
 *==============================================================================*/

/**
 * @brief  通过 USART3 发送一个字符（阻塞）
 * @param  ch : 要发送的字符
 */
void USART3_SendChar(uint8_t ch)
{
    while ((USART3->SR & 0x40) == 0);
    USART3->DR = ch;
}

/**
 * @brief  通过 USART3 发送字符串（阻塞）
 * @param  str : 以 '\0' 结尾的字符串
 */
void USART3_SendString(uint8_t *str)
{
    while (*str)
    {
        USART3_SendChar(*str++);
    }
}

/*==============================================================================
 * 接收回调设置
 *==============================================================================*/

/**
 * @brief  注册用户接收回调函数
 * @param  callback : 回调函数指针，每收到 1 字节中断中调用
 *                   传 NULL 可取消注册
 */
void USART3_SetRxCallback(void (*callback)(uint8_t data))
{
    usart3_rx_callback = callback;
}

/*==============================================================================
 * 中断服务函数
 *==============================================================================*/

/**
 * @brief  USART3 中断服务函数
 * @note   需在 stm32f1xx_it.c 或启动文件中注册
 */
void USART3_IRQHandler(void)
{
    HAL_UART_IRQHandler(&g_uart3_handle);
}

/*==============================================================================
 * 接收完成回调（由 HAL 自动调用）
 * 此函数定义在 usart.c 中，此处留空为其声明说明。
 * usart.c 中的 HAL_UART_RxCpltCallback 已追加 USART3 分支：
 *
 *   if (huart->Instance == USART3) {
 *       if (usart3_rx_callback != NULL) {
 *           usart3_rx_callback(g_uart3_rxdata);
 *       }
 *       HAL_UART_Receive_IT(&g_uart3_handle, &g_uart3_rxdata, 1);
 *   }
 *==============================================================================*/

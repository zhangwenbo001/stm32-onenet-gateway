/**
 ****************************************************************************************************
 * @file        usart2.c
 * @version     V2.0
 * @date        2026-06-21
 * @brief       USART2 驱动 — DMA 循环接收 + UART IDLE 帧检测 (HAL + FreeRTOS)
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6, 72MHz)
 * 库       : STM32F1xx HAL 库 + FreeRTOS V10.4+
 * 接口     : PA2(TX) / PA3(RX), 115200-8-N-1
 * 用途     : ESP8266 WiFi 模块通信
 *
 * ┌──────────────────────────────────────────────────────────────┐
 * │                DMA + IDLE 接收架构                            │
 * ├──────────────────────────────────────────────────────────────┤
 * │ DMA1_Ch6 循环模式: 将 USART2->DR 自动搬运到 g_usart2_dma_buf  │
 * │ UART IDLE 中断:     一帧数据接收完毕时触发，计算实际接收长度    │
 * │ 数据处理:            在 IDLE 中断回调中逐字节调用              │
 * │                      usart2_rx_callback 处理数据              │
 * └──────────────────────────────────────────────────────────────┘
 *
 * 性能收益:
 *   — 中断频率: 115200bps 下从 ~11520 次/s(单字节中断) 降至 ~100 次/s(DMA+IDLE)
 *   — CPU 占用: 大幅降低，为 WiFi AT 指令响应和 MQTT 协议处理释放算力
 *   — 缓冲区:   512 字节循环缓冲区，覆盖最大 HTTP 响应长度
 *
 * 与 usart.c 的关系:
 *   HAL_UART_MspInit (DMA/GPIO/NVIC 初始化) 在 usart.c 中统一实现，
 *   非阻塞中断回调 HAL_UART_RxCpltCallback 也在 usart.c 中统一处理。
 *   本文件职责: 上层 API (发送/回调注册/缓冲区管理) + 非阻塞模式启动。
 *
 * 变更历史:
 *   V1.0 20260616  首次发布：中断单字节接收 (HAL_UART_Receive_IT)
 *   V2.0 20260621  升级为 DMA+IDLE 循环接收，大幅降低中断频率
 *
 ****************************************************************************************************
 */

#include "usart2.h"
#include "./SYSTEM/usart/usart.h"
#include <string.h>
#include <stdio.h>

/*----------------------------------------------------------------------------*/
/* 全局变量
 *----------------------------------------------------------------------------*/

UART_HandleTypeDef g_uart2_handle;
DMA_HandleTypeDef  hdma_usart2_rx;
uint8_t            g_uart2_rxdata;
uint8_t            g_usart2_dma_buf[USART2_DMA_BUF_SIZE];
uint16_t           g_usart2_dma_tail = 0;
void             (*usart2_rx_callback)(uint8_t data) = NULL;

/*==============================================================================
 * DMA 缓冲区消费 — 获取已收到但未处理的字节数
 *==============================================================================*/

/**
 * @brief  计算 DMA 环形缓冲区中已收到但未消费的字节数
 * @return 未消费字节数（0 ~ USART2_DMA_BUF_SIZE）
 */
uint16_t USART2_GetRxCount(void)
{
    uint16_t head;
    uint16_t count;

    head = USART2_DMA_BUF_SIZE - (uint16_t)__HAL_DMA_GET_COUNTER(&hdma_usart2_rx);

    if (head >= g_usart2_dma_tail)
        count = head - g_usart2_dma_tail;
    else
        count = USART2_DMA_BUF_SIZE - g_usart2_dma_tail + head;

    return count;
}

/*==============================================================================
 * DMA 缓冲区消费 — 将新数据喂给上层回调
 *==============================================================================*/

/**
 * @brief  消费 DMA 缓冲区中自上次消费以来的新数据
 * @note   由中断回调（HT/TC/IDLE）调用，逐字节通过 usart2_rx_callback 传给 ESP8266
 */
void USART2_ConsumeDmaRx(void)
{
    uint16_t head = USART2_DMA_BUF_SIZE - (uint16_t)__HAL_DMA_GET_COUNTER(&hdma_usart2_rx);
    uint16_t consumed = 0;

    while (g_usart2_dma_tail != head)
    {
        if (usart2_rx_callback != NULL)
            usart2_rx_callback(g_usart2_dma_buf[g_usart2_dma_tail]);

        g_usart2_dma_tail++;
        if (g_usart2_dma_tail >= USART2_DMA_BUF_SIZE)
            g_usart2_dma_tail = 0;
        consumed++;
    }

#if USART2_DMA_DEBUG
    if (consumed > 0)
        printf("[DMA] consumed %3d bytes, tail=%3d head=%3d\r\n", consumed, g_usart2_dma_tail, head);
#endif
}

/*==============================================================================
 * USART2 初始化（DMA+IDLE 版）
 *==============================================================================*/

/**
 * @brief  初始化 USART2（PA2=TX, PA3=RX）— DMA 循环接收 + UART IDLE
 * @param  baudrate : 波特率（如 115200）
 */
void USART2_Init(uint32_t baudrate)
{
    g_uart2_handle.Instance          = USART2;
    g_uart2_handle.Init.BaudRate     = baudrate;
    g_uart2_handle.Init.WordLength   = UART_WORDLENGTH_8B;
    g_uart2_handle.Init.StopBits     = UART_STOPBITS_1;
    g_uart2_handle.Init.Parity       = UART_PARITY_NONE;
    g_uart2_handle.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    g_uart2_handle.Init.Mode         = UART_MODE_TX_RX;
    HAL_UART_Init(&g_uart2_handle);

    __HAL_LINKDMA(&g_uart2_handle, hdmarx, hdma_usart2_rx);

    g_usart2_dma_tail = 0;
    HAL_UART_Receive_DMA(&g_uart2_handle, g_usart2_dma_buf, USART2_DMA_BUF_SIZE);

    __HAL_UART_ENABLE_IT(&g_uart2_handle, UART_IT_IDLE);

#if USART2_DMA_DEBUG
    printf("[USART2] Init OK, DMA buf=%d ch=DMA1_Ch6 baud=%d\r\n",
           USART2_DMA_BUF_SIZE, (int)baudrate);
#endif
}

/*==============================================================================
 * 发送（阻塞模式）
 *==============================================================================*/

/**
 * @brief  通过 USART2 发送一个字符（阻塞）
 */
void USART2_SendChar(uint8_t ch)
{
    while ((USART2->SR & 0x40) == 0);
    USART2->DR = ch;
}

/**
 * @brief  通过 USART2 发送字符串（阻塞）
 */
void USART2_SendString(uint8_t *str)
{
    while (*str)
        USART2_SendChar(*str++);
}

/**
 * @brief  通过 USART2 发送指定长度的二进制数据（阻塞）
 */
void USART2_SendData(const uint8_t *data, uint16_t len)
{
    uint16_t i;
    for (i = 0; i < len; i++)
        USART2_SendChar(data[i]);
}

/*==============================================================================
 * 接收回调注册（接口不变）
 *==============================================================================*/

void USART2_SetRxCallback(void (*callback)(uint8_t data))
{
    usart2_rx_callback = callback;
}

/*==============================================================================
 * USART2 中断服务函数
 *==============================================================================*/

/**
 * @brief  USART2 中断服务函数
 * @note   处理 HAL 标准中断 + 手动检测 UART IDLE 标志
 */
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&g_uart2_handle);

    if (__HAL_UART_GET_FLAG(&g_uart2_handle, UART_FLAG_IDLE))
    {
        __HAL_UART_CLEAR_IDLEFLAG(&g_uart2_handle);

#if USART2_DMA_DEBUG
        {
            uint16_t pending = USART2_GetRxCount();
            if (pending > 0)
                printf("[DMA] IDLE: %d bytes pending -> consuming\r\n", pending);
        }
#endif
        USART2_ConsumeDmaRx();
    }
}

/*==============================================================================
 * HAL 回调 — DMA 传输半满（256 字节）
 *==============================================================================*/

/**
 * @brief  DMA 半满回调，被 HAL_UART_IRQHandler 内部调用
 */
void HAL_UART_RxHalfCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
#if USART2_DMA_DEBUG
        printf("[DMA] HT interrupt, 256 bytes window\r\n");
#endif
        USART2_ConsumeDmaRx();
    }
}

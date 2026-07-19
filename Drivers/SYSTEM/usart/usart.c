/**
 ****************************************************************************************************
 * @file        usart.c
 * @author      正点原子团队(ALIENTEK)
 * @version     V1.2
 * @date        2020-04-20 / 修改 2026-06-16
 * @brief       串口初始化驱动 — USART1(printf调试) + USART2(ESP8266 WiFi) + USART3(预留)
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6, 72MHz)
 * 库       : STM32F1xx HAL 库
 *
 * 本文件是串口驱动的核心底层，统一管理 USART1/2/3 的硬件初始化:
 *   — USART1 (PA9/PA10): 调试日志输出，重定向 printf，115200-8-N-1
 *   — USART2 (PA2/PA3):  ESP8266 WiFi 模块通信，115200-8-N-1, DMA+IDLE
 *   — USART3 (PB10/PB11): 预留扩展，9600-8-N-1, 中断单字节
 *
 * 统一初始化入口:
 *   HAL_UART_MspInit(): 由 HAL_UART_Init() 自动调用，根据 huart->Instance
 *                       分发到 USART1/2/3 各自的 GPIO + DMA + NVIC 配置
 *
 * 统一中断回调:
 *   HAL_UART_RxCpltCallback(): 按 USART 实例分发接收数据到各上层驱动
 *
 * 修改历史:
 *   V1.0 20211103  首次发布 (正点原子): USART1 printf 支持
 *   V1.1 20260613  追加 USART3 支持，在 MspInit/RxCpltCallback 增加 USART3 分支
 *   V1.2 20260616  追加 USART2 支持，为 ESP8266 WiFi 模块提供 DMA+IDLE 收发通道
 *
 ****************************************************************************************************
 */

#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/usart/usart.h"
#include "usart2.h"
#include "usart3.h"

/******************************************************************************************/
/* 加入以下代码, 支持printf函数, 而不需要选择 use MicroLIB */

#if 1

#if (__ARMCC_VERSION >= 6010050)            /* 使用AC6编译器时 */
__asm(".global __use_no_semihosting\n\t");  /* 声明不使用半主机模式 */
__asm(".global __ARM_use_no_argv \n\t");    /* AC6下需要声明main函数为无参数形式，否则部分例程可能出现半主机模式 */

#else
/* 使用AC5编译器时, 要在这里定义__FILE 和 不使用半主机模式 */
#pragma import(__use_no_semihosting)

struct __FILE
{
    int handle;
};

#endif

/* 不使用半主机模式，至少需要重定义_ttywrch\_sys_exit\_sys_command_string等函数,以同时兼容AC6和AC5模式 */
int _ttywrch(int ch)
{
    ch = ch;
    return ch;
}

void _sys_exit(int x)
{
    x = x;
}

char *_sys_command_string(char *cmd, int len)
{
    return NULL;
}

FILE __stdout;

int fputc(int ch, FILE *f)
{
    while ((USART_UX->SR & 0X40) == 0);
    USART_UX->DR = (uint8_t)ch;
    return ch;
}
#endif
/******************************************************************************************/

#if USART_EN_RX

uint8_t  g_usart_rx_buf[USART_REC_LEN];
uint16_t g_usart_rx_sta = 0;
uint8_t  g_rx_buffer[RXBUFFERSIZE];

UART_HandleTypeDef g_uart1_handle;

void usart_init(uint32_t baudrate)
{
    g_uart1_handle.Instance          = USART_UX;
    g_uart1_handle.Init.BaudRate     = baudrate;
    g_uart1_handle.Init.WordLength   = UART_WORDLENGTH_8B;
    g_uart1_handle.Init.StopBits     = UART_STOPBITS_1;
    g_uart1_handle.Init.Parity       = UART_PARITY_NONE;
    g_uart1_handle.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    g_uart1_handle.Init.Mode         = UART_MODE_TX_RX;
    HAL_UART_Init(&g_uart1_handle);

    HAL_UART_Receive_IT(&g_uart1_handle, (uint8_t *)g_rx_buffer, RXBUFFERSIZE);
}

void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef gpio_init_struct = {0};

    if (huart->Instance == USART_UX)
    {
        USART_TX_GPIO_CLK_ENABLE();
        USART_RX_GPIO_CLK_ENABLE();
        USART_UX_CLK_ENABLE();

        gpio_init_struct.Pin   = USART_TX_GPIO_PIN;
        gpio_init_struct.Mode  = GPIO_MODE_AF_PP;
        gpio_init_struct.Pull  = GPIO_PULLUP;
        gpio_init_struct.Speed = GPIO_SPEED_FREQ_HIGH;
        HAL_GPIO_Init(USART_TX_GPIO_PORT, &gpio_init_struct);

        gpio_init_struct.Pin   = USART_RX_GPIO_PIN;
        gpio_init_struct.Mode  = GPIO_MODE_AF_INPUT;
        HAL_GPIO_Init(USART_RX_GPIO_PORT, &gpio_init_struct);

        HAL_NVIC_EnableIRQ(USART_UX_IRQn);
        HAL_NVIC_SetPriority(USART_UX_IRQn, 3, 3);
    }
    else if (huart->Instance == USART2)
    {
        __HAL_RCC_GPIOA_CLK_ENABLE();
        __HAL_RCC_USART2_CLK_ENABLE();

        /* PA2 = TX (复用推挽输出) */
        gpio_init_struct.Pin   = GPIO_PIN_2;
        gpio_init_struct.Mode  = GPIO_MODE_AF_PP;
        gpio_init_struct.Pull  = GPIO_PULLUP;
        gpio_init_struct.Speed = GPIO_SPEED_FREQ_HIGH;
        HAL_GPIO_Init(GPIOA, &gpio_init_struct);

        /* PA3 = RX (浮空输入) */
        gpio_init_struct.Pin   = GPIO_PIN_3;
        gpio_init_struct.Mode  = GPIO_MODE_INPUT;
        gpio_init_struct.Pull  = GPIO_NOPULL;
        HAL_GPIO_Init(GPIOA, &gpio_init_struct);

        HAL_NVIC_SetPriority(USART2_IRQn, 5, 0);
        HAL_NVIC_EnableIRQ(USART2_IRQn);

        __HAL_RCC_DMA1_CLK_ENABLE();

        hdma_usart2_rx.Instance                 = DMA1_Channel6;
        hdma_usart2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY;
        hdma_usart2_rx.Init.PeriphInc           = DMA_PINC_DISABLE;
        hdma_usart2_rx.Init.MemInc              = DMA_MINC_ENABLE;
        hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
        hdma_usart2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
        hdma_usart2_rx.Init.Mode                = DMA_CIRCULAR;
        hdma_usart2_rx.Init.Priority            = DMA_PRIORITY_HIGH;

        HAL_DMA_Init(&hdma_usart2_rx);

        HAL_NVIC_SetPriority(DMA1_Channel6_IRQn, 6, 0);
        HAL_NVIC_EnableIRQ(DMA1_Channel6_IRQn);
    }
    else if (huart->Instance == USART3)
    {
        __HAL_RCC_GPIOB_CLK_ENABLE();
        __HAL_RCC_USART3_CLK_ENABLE();

        /* PB10 = TX (复用推挽输出) */
        gpio_init_struct.Pin   = GPIO_PIN_10;
        gpio_init_struct.Mode  = GPIO_MODE_AF_PP;
        gpio_init_struct.Pull  = GPIO_PULLUP;
        gpio_init_struct.Speed = GPIO_SPEED_FREQ_HIGH;
        HAL_GPIO_Init(GPIOB, &gpio_init_struct);

        /* PB11 = RX (输入模式，同 USART2 方式) */
        gpio_init_struct.Pin   = GPIO_PIN_11;
        gpio_init_struct.Mode  = GPIO_MODE_INPUT;
        gpio_init_struct.Pull  = GPIO_PULLUP;
        HAL_GPIO_Init(GPIOB, &gpio_init_struct);

        HAL_NVIC_SetPriority(USART3_IRQn, 5, 0);
        HAL_NVIC_EnableIRQ(USART3_IRQn);
    }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART_UX)
    {
        if ((g_usart_rx_sta & 0x8000) == 0)
        {
            if (g_usart_rx_sta & 0x4000)
            {
                if (g_rx_buffer[0] != 0x0a)
                {
                    g_usart_rx_sta = 0;
                }
                else
                {
                    g_usart_rx_sta |= 0x8000;
                }
            }
            else
            {
                if (g_rx_buffer[0] == 0x0d)
                    g_usart_rx_sta |= 0x4000;
                else
                {
                    g_usart_rx_buf[g_usart_rx_sta & 0X3FFF] = g_rx_buffer[0];
                    g_usart_rx_sta++;

                    if (g_usart_rx_sta > (USART_REC_LEN - 1))
                    {
                        g_usart_rx_sta = 0;
                    }
                }
            }
        }
        HAL_UART_Receive_IT(&g_uart1_handle, (uint8_t *)g_rx_buffer, RXBUFFERSIZE);
    }
    else if (huart->Instance == USART2)
    {
        USART2_ConsumeDmaRx();
    }
    else if (huart->Instance == USART3)
    {
        if (usart3_rx_callback != NULL)
        {
            usart3_rx_callback(g_uart3_rxdata);
        }
        HAL_UART_Receive_IT(&g_uart3_handle, &g_uart3_rxdata, 1);
    }
}

void USART_UX_IRQHandler(void)
{
    HAL_UART_IRQHandler(&g_uart1_handle);
}

#endif

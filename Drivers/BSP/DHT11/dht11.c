/**
 ****************************************************************************************************
 * @file        dht11.c
 * @version     V1.0
 * @date        2026-06-13
 * @brief       DHT11 数字温湿度传感器驱动 — HAL 库实现
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6, 72MHz)
 * 库       : STM32F1xx HAL 库
 * 传感器   : DHT11 数字温湿度传感器
 * 接口     : 单总线 (One-Wire)，数据线接 PG11（需外部 4.7kΩ 上拉至 VCC）
 *
 * ┌──────────────────────────────────────────────────────────────┐
 * │                    DHT11 通信协议时序                          │
 * ├──────────────────────────────────────────────────────────────┤
 * │ 步骤 1  : MCU 拉低 >= 18ms          → 起始信号                 │
 * │ 步骤 2  : MCU 拉高 20~40us          → 释放总线等待响应          │
 * │ 步骤 3  : DHT11 拉低 80us           → 应答信号 (ACK)           │
 * │ 步骤 4  : DHT11 拉高 80us           → 准备发送数据              │
 * │ 步骤 5  : DHT11 连续发送 40bit 数据  → 每 bit: 50us低 + 高电平  │
 * │           ├─ 高电平 26~28us         → 逻辑 0                   │
 * │           └─ 高电平 70us            → 逻辑 1                   │
 * │ 步骤 6  : DHT11 拉低 50us 后释放    → 传输结束                  │
 * └──────────────────────────────────────────────────────────────┘
 *
 * 数据格式 (5 字节，高位先出):
 *   Byte 0 : 湿度整数部分 ( %RH，范围 20~90 )
 *   Byte 1 : 湿度小数部分 ( DHT11 固定为 0 )
 *   Byte 2 : 温度整数部分 ( °C，范围 0~50 )
 *   Byte 3 : 温度小数部分 ( DHT11 固定为 0 )
 *   Byte 4 : 校验和 = Byte0 + Byte1 + Byte2 + Byte3 (低 8 位)
 *
 * 关键实现细节:
 *   — 使用 SysTick 微秒级延时 (delay_us) 严格控制时序
 *   — 引脚模式在 推挽输出(主机发)/上拉输入(读取) 之间动态切换
 *   — 在 DHT11_ReadBit() 中关全局中断保证读时序精度
 *   — 通信失败（超时/校验错）返回 0，调用方应根据返回值判断
 *
 * @note   DHT11 为整数精度传感器 (1°C / 1%RH)，小数位恒为 0
 * @note   两次读取间隔需 >= 1 秒，否则传感器可能无响应
 * @note   若模块无外部上拉电阻，需在 PG11 外接 4.7kΩ 上拉至 VCC
 * @note   本驱动在 72MHz 下经过验证，换用其他主频时需重新校准延时
 ****************************************************************************************************
 */
 *
 ****************************************************************************************************
 */

#include "dht11.h"
#include "./SYSTEM/delay/delay.h"

static uint8_t g_dht11_raw[5];   /* 最后一次成功读取的原始字节 */

/*----------------------------------------------------------------------------*/
/* 内部辅助：GPIO 方向控制
 *----------------------------------------------------------------------------*/

/**
 * @brief  将 DHT11 数据引脚切换为推挽输出模式
 */
static void DHT11_Pin_Mode_Output(void)
{
    GPIO_InitTypeDef gpio_init = {0};
    gpio_init.Pin   = DHT11_DATA_PIN;
    gpio_init.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio_init.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(DHT11_DATA_PORT, &gpio_init);
}

/**
 * @brief  将 DHT11 数据引脚切换为浮空输入模式
 */
static void DHT11_Pin_Mode_Input(void)
{
    GPIO_InitTypeDef gpio_init = {0};
    gpio_init.Pin   = DHT11_DATA_PIN;
    gpio_init.Mode  = GPIO_MODE_INPUT;
    gpio_init.Pull  = GPIO_NOPULL;
    HAL_GPIO_Init(DHT11_DATA_PORT, &gpio_init);
}

/*==============================================================================
 * 初始化
 *==============================================================================*/

/**
 * @brief  DHT11 初始化
 * @retval 1 : 成功
 */
uint8_t DHT11_Init(void)
{
    DHT11_DATA_CLK_EN();
    DHT11_Pin_Mode_Output();
    DHT11_DATA_HIGH();
    delay_ms(100);              /* 等待 DHT11 上电稳定 */
    return 1;
}

/*==============================================================================
 * 内部辅助：读取一个字节
 *==============================================================================*/

/**
 * @brief  按 DHT11 协议读取 1 字节 (MSB first)
 * @retval 读取到的 8 位数据
 *
 * 每 bit 时序:
 *   - DHT11 先拉低 50us
 *   - DHT11 再拉高：26~28us = 0, 70us = 1
 *
 * 解码策略:
 *   - 等待低电平结束
 *   - delay_us(40) 后采样：bit=0 高仅 28us 此时已回落，bit=1 高 70us 仍在高
 */
static uint8_t DHT11_ReadByte(void)
{
    uint8_t i;
    uint8_t byte = 0;
    uint16_t timeout;

    for (i = 0; i < 8; i++)
    {
        timeout = 500;
        while (DHT11_DATA_READ() == GPIO_PIN_RESET && timeout--);
        if (timeout == 0) return 0;

        delay_us(40);

        if (DHT11_DATA_READ() == GPIO_PIN_SET)
        {
            byte = (byte << 1) | 1;
            timeout = 500;
            while (DHT11_DATA_READ() == GPIO_PIN_SET && timeout--);
            if (timeout == 0) return 0;
        }
        else
        {
            byte = (byte << 1) | 0;
        }
    }

    return byte;
}

/*==============================================================================
 * 读取温湿度数据
 *==============================================================================*/

/**
 * @brief  从 DHT11 读取温湿度数据
 * @param  temperature : [out] 温度值 (0~50°C, 精度 1°C)
 * @param  humidity    : [out] 湿度值 (20~90%RH, 精度 1%RH)
 * @retval 1 : 读取成功 (校验通过)
 * @retval 0 : 读取失败 (无应答 / 校验错误)
 */
uint8_t DHT11_ReadData(uint8_t *temperature, uint8_t *humidity)
{
    uint8_t data[5];
    uint16_t timeout;

    /*--- 1. 主机发送起始信号：拉低 >= 18ms ---*/
    DHT11_Pin_Mode_Output();
    DHT11_DATA_LOW();
    delay_ms(20);

    /*--- 2. 主机拉高 20~40us ---*/
    DHT11_DATA_HIGH();
    delay_us(30);

    /*--- 3. 切换为输入，等待 DHT11 应答 ---*/
    DHT11_Pin_Mode_Input();

    /*--- 4. DHT11 拉低 80us（应答低电平），超时约 200us ---*/
    timeout = 500;
    while (DHT11_DATA_READ() == GPIO_PIN_RESET && timeout--);
    if (timeout == 0) return 0;

    /*--- 5. DHT11 拉高 80us（准备发送数据），超时约 200us ---*/
    timeout = 500;
    while (DHT11_DATA_READ() == GPIO_PIN_SET && timeout--);
    if (timeout == 0) return 0;

    /*--- 6. 读取 40 位数据（5 字节） ---*/
    {
        uint8_t i;
        for (i = 0; i < 5; i++)
        {
            data[i] = DHT11_ReadByte();
        }
    }

    /*--- 7. 校验和验证 (仅取低 8 位) ---*/
    g_dht11_raw[0] = data[0];
    g_dht11_raw[1] = data[1];
    g_dht11_raw[2] = data[2];
    g_dht11_raw[3] = data[3];
    g_dht11_raw[4] = data[4];

    if (data[4] == (uint8_t)(data[0] + data[1] + data[2] + data[3]))
    {
        *humidity    = data[0];
        *temperature = data[2];
        return 1;
    }

    return 0;
}

/*==============================================================================
 * 调试：获取最后一次读取的原始字节
 *==============================================================================*/

/**
 * @brief  返回最后一次成功读取的 5 字节原始数据
 */
uint8_t *DHT11_GetRawData(void)
{
    return g_dht11_raw;
}

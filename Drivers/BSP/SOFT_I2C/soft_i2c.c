/**
 ****************************************************************************************************
 * @file        soft_i2c.c
 * @version     V1.2
 * @date        2026-06-16
 * @brief       软件模拟 I2C 总线驱动 — GPIO 推挽/输入动态切换版 (SSD1306 OLED 专用)
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台   : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6, 72MHz)
 * 硬件平台   : ALIENTEK Elite STM32F103 V2
 * 库         : STM32F1xx HAL 库
 * 引脚分配   : PA5 = SCL (时钟线), PA7 = SDA (数据线)
 *
 * 实现策略 — GPIO 推挽输出 / 上拉输入 动态切换:
 *   STM32F1 的 GPIO 上拉/下拉仅在输入模式下生效，开漏输出模式不启用内部上拉。
 *   为在不外接上拉电阻的情况下可靠驱动 I2C 总线，本驱动采用以下策略：
 *     — 输出 HIGH : 切为推挽输出，写 SET   (主动驱动高电平)
 *     — 输出 LOW  : 切为推挽输出，写 RESET (主动驱动低电平)
 *     — 读取 SDA  : 切为输入模式，启用上拉  (释放总线时引脚被内部上拉抬高)
 *     — 切换开销  : 单条寄存器写入 (~10ns)，对 I2C 时序无实质影响
 *
 * I2C 总线时序:
 *   — 标准模式 (100kHz) : SCL 周期 10us
 *   — 快速模式 (400kHz) : SCL 周期 2.5us
 *   — 本驱动默认约 100kHz (无延时，纯 CPU 指令耗时)
 *
 * 修改历史:
 *   V1.0 20260610  首次发布：从 SPL 版移植至 HAL 库，使用开漏输出 + 内部上拉 (不生效)
 *   V1.1 20260610  修复：改为推挽输出/输入模式动态切换，解决无外部上拉时 SDA 浮空问题
 *   V1.2 20260616  引脚调整：SCL PA6→PA5, SDA PA5→PA7 (SSD1306 OLED 使用)
 *                  接口变更：函数名前缀 Soft_I2C_ 改为 Soft_I2C_
 *
 ****************************************************************************************************
 */
 *
 * @warning  本模块采用阻塞式延时实现 I2C 时序，在 FreeRTOS 环境中调用时
 *           会短暂占用 CPU，请确保调用上下文允许微秒级阻塞等待。
 *
 ****************************************************************************************************
 */

#include "soft_i2c.h"
#include "./SYSTEM/delay/delay.h"

/**
 * @brief  I2C 等待应答超时时间（微秒）
 */
#define I2C_ACK_TIMEOUT_US     1000UL

/*----------------------------------------------------------------------------*/
/* 内部辅助：SDA 方向控制
 *----------------------------------------------------------------------------*/
static void sda_out(void)
{
    GPIO_InitTypeDef init = {0};
    init.Pin   = SOFT_I2C_SDA_PIN;
    init.Mode  = GPIO_MODE_OUTPUT_PP;

    init.Pull  = GPIO_NOPULL;
    init.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(SOFT_I2C_PORT, &init);
}

static void sda_in(void)
{
    GPIO_InitTypeDef init = {0};
    init.Pin   = SOFT_I2C_SDA_PIN;
    init.Mode  = GPIO_MODE_INPUT;
    init.Pull  = GPIO_PULLUP;

    HAL_GPIO_Init(SOFT_I2C_PORT, &init);
}

/**
 * @brief  软件 I2C 初始化
 *         SCL 始终为推挽输出；SDA 初始化为输入+上拉（释放总线）
 */
void Soft_I2C_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    SOFT_I2C_CLK_EN();

    /* SCL : 推挽输出 */
    GPIO_InitStruct.Pin   = SOFT_I2C_SCL_PIN;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(SOFT_I2C_PORT, &GPIO_InitStruct);

    /* SDA : 输入 + 上拉（释放总线） */
    sda_in();

    SDA_HIGH();
    delay_us(5);
    SCL_HIGH();
    delay_us(5);
}

/**
 * @brief  产生 I2C 起始信号
 *         SCL 高电平期间，SDA 产生下降沿
 */
void Soft_I2C_Start(void)
{
    sda_out();
    SDA_HIGH();
    delay_us(5);
    SCL_HIGH();
    delay_us(5);
    SDA_LOW();
    delay_us(5);
    SCL_LOW();
    delay_us(5);
}

/**
 * @brief  产生 I2C 停止信号
 *         SCL 高电平期间，SDA 产生上升沿，结束后 SDA 切回输入释放总线
 */
void Soft_I2C_Stop(void)
{
    sda_out();
    SDA_LOW();
    delay_us(5);
    SCL_HIGH();
    delay_us(5);
    SDA_HIGH();
    delay_us(5);
    sda_in();
}

/**
 * @brief  I2C 发送一个字节数据 (MSB first)
 *         发送完成后释放 SDA（切回输入模式）等待从机应答
 */
void Soft_I2C_SendByte(uint8_t data)
{
    uint8_t i;

    sda_out();

    for (i = 0; i < 8; i++)
    {
        if (data & 0x80)
        {
            SDA_HIGH();
        }
        else
        {
            SDA_LOW();
        }
        delay_us(2);

        SCL_HIGH();
        delay_us(5);
        SCL_LOW();
        delay_us(2);

        data <<= 1;
    }

    /* 释放 SDA 总线，由从机驱动应答信号 */
    sda_in();
    SDA_HIGH();
}

/**
 * @brief  I2C 接收一个字节数据 (MSB first)
 */
uint8_t Soft_I2C_ReadByte(uint8_t ack)
{
    uint8_t i;
    uint8_t data = 0;

    /* 释放 SDA 总线 */
    sda_in();
    SDA_HIGH();
    delay_us(2);

    for (i = 0; i < 8; i++)
    {
        data <<= 1;

        SCL_LOW();
        delay_us(2);
        SCL_HIGH();
        delay_us(5);

        if (SDA_READ())
        {
            data |= 0x01;
        }

        SCL_LOW();
        delay_us(2);
    }

    if (ack)
    {
        Soft_I2C_Ack();
    }
    else
    {
        Soft_I2C_NAck();
    }

    return data;
}

/**
 * @brief  等待从机返回应答信号
 * @retval 1 = ACK, 0 = NACK
 */
uint8_t Soft_I2C_WaitAck(void)
{
    uint8_t  ack     = 0;
    uint32_t timeout = I2C_ACK_TIMEOUT_US;

    /* SDA 需处于输入模式（由于 SendByte 末尾已调用了 sda_in()，此处不重复） */
    SCL_LOW();
    delay_us(2);
    SDA_HIGH();
    delay_us(2);
    SCL_HIGH();
    delay_us(5);

    while (timeout > 0)
    {
        if (SDA_READ() == 0)
        {
            ack = 1;
            break;
        }
        delay_us(1);
        timeout--;
    }

    SCL_LOW();

    return ack;
}

/**
 * @brief  发送 ACK 应答信号
 */
void Soft_I2C_Ack(void)
{
    sda_out();
    SDA_LOW();
    delay_us(2);
    SCL_HIGH();
    delay_us(5);
    SCL_LOW();
    delay_us(2);
    sda_in();
    SDA_HIGH();
}

/**
 * @brief  发送 NACK 非应答信号
 */
void Soft_I2C_NAck(void)
{
    sda_out();
    SDA_HIGH();
    delay_us(2);
    SCL_HIGH();
    delay_us(5);
    SCL_LOW();
    delay_us(2);
    sda_in();
}

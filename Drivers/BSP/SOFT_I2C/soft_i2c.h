/**
 ****************************************************************************************************
 * @file        soft_i2c.h
 * @version     V1.2
 * @date        2026-06-16
 * @brief       软件模拟 I2C 总线驱动 — 头文件 (SSD1306 OLED 专用)
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台   : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6)
 * 库         : STM32F1xx HAL 库
 * 引脚分配   : PA5 = SCL, PA7 = SDA (无外部上拉电阻)
 *
 * API 调用顺序:
 *   1. Soft_I2C_Init()                      — 初始化 GPIO 为推挽输出
 *   2. Soft_I2C_Start()                     — 发送起始信号
 *   3. Soft_I2C_SendByte(addr)              — 发送从机地址 + 写
 *   4. Soft_I2C_WaitAck()                   — 等待 ACK
 *   5. Soft_I2C_SendByte(data) / ReadByte() — 传输数据
 *   6. Soft_I2C_Stop()                      — 发送停止信号
 *
 * 修改历史:
 *   V1.0 20260610  首次发布：从 SPL 版移植至 HAL 库
 *   V1.2 20260616  引脚调整：PA5=SCL, PA7=SDA
 *
 ****************************************************************************************************
 */

#ifndef __SOFT_I2C_H
#define __SOFT_I2C_H

#include <stdint.h>
#include "stm32f1xx.h"

/*==============================================================================
 * 软件 I2C 硬件引脚定义
 *==============================================================================*/

#define SOFT_I2C_SDA_PIN    GPIO_PIN_7           /**< I2C 数据线引脚: PA7 */
#define SOFT_I2C_SCL_PIN    GPIO_PIN_5           /**< I2C 时钟线引脚: PA5 */
#define SOFT_I2C_PORT       GPIOA                /**< I2C GPIO 端口 */
#define SOFT_I2C_CLK_EN()   __HAL_RCC_GPIOA_CLK_ENABLE() /**< 使能 GPIOA 时钟 */

/*==============================================================================
 * 引脚电平操控宏定义
 *==============================================================================*/

/** @brief 将 SDA 引脚置为高电平（释放总线） */
#define SDA_HIGH()          HAL_GPIO_WritePin(SOFT_I2C_PORT, SOFT_I2C_SDA_PIN, GPIO_PIN_SET)

/** @brief 将 SDA 引脚置为低电平（占用总线） */
#define SDA_LOW()           HAL_GPIO_WritePin(SOFT_I2C_PORT, SOFT_I2C_SDA_PIN, GPIO_PIN_RESET)

/** @brief 将 SCL 引脚置为高电平 */
#define SCL_HIGH()          HAL_GPIO_WritePin(SOFT_I2C_PORT, SOFT_I2C_SCL_PIN, GPIO_PIN_SET)

/** @brief 将 SCL 引脚置为低电平 */
#define SCL_LOW()           HAL_GPIO_WritePin(SOFT_I2C_PORT, SOFT_I2C_SCL_PIN, GPIO_PIN_RESET)

/** @brief 读取 SDA 引脚当前电平
 *  @retval GPIO_PIN_SET (1) : 高电平
 *  @retval GPIO_PIN_RESET (0) : 低电平 */
#define SDA_READ()          HAL_GPIO_ReadPin(SOFT_I2C_PORT, SOFT_I2C_SDA_PIN)

/** @brief 读取 SCL 引脚当前电平（可选调试功能）
 *  @retval GPIO_PIN_SET (1) : 高电平
 *  @retval GPIO_PIN_RESET (0) : 低电平 */
#define SCL_READ()          HAL_GPIO_ReadPin(SOFT_I2C_PORT, SOFT_I2C_SCL_PIN)

/*==============================================================================
 * 函数声明
 *==============================================================================*/

/**
 * @brief  软件 I2C 初始化
 * @param  无
 * @retval 无
 * @note   初始化 I2C 引脚为开漏输出模式，释放 SDA 和 SCL 总线至高电平
 *         须在任何 I2C 通信操作之前调用此函数
 */
void Soft_I2C_Init(void);

/**
 * @brief  产生 I2C 起始信号
 * @param  无
 * @retval 无
 * @note   SCL 高电平期间，SDA 产生下降沿。表示一次 I2C 数据传输的开始
 */
void Soft_I2C_Start(void);

/**
 * @brief  产生 I2C 停止信号
 * @param  无
 * @retval 无
 * @note   SCL 高电平期间，SDA 产生上升沿。表示一次 I2C 数据传输的结束
 */
void Soft_I2C_Stop(void);

/**
 * @brief  I2C 发送一个字节数据
 * @param  data : 待发送的 8 位数据
 * @retval 无
 * @note   从高位(MSB)到低位(LSB)依次发送，发送完成后释放 SDA 等待从机应答
 *         发送后应紧接着调用 Soft_I2C_WaitAck() 获取应答状态
 */
void Soft_I2C_SendByte(uint8_t data);

/**
 * @brief  I2C 接收一个字节数据
 * @param  ack : 应答控制标志
 *         @arg 1 : 接收后发送 ACK 信号（通知从机继续发送）
 *         @arg 0 : 接收后发送 NACK 信号（通知从机停止发送）
 * @retval 接收到的 8 位数据
 * @note   从高位(MSB)到低位(LSB)依次接收，最后根据 ack 参数产生应答/非应答
 */
uint8_t Soft_I2C_ReadByte(uint8_t ack);

/**
 * @brief  等待从机应答信号
 * @param  无
 * @retval 1 : 收到应答 (ACK)
 * @retval 0 : 未收到应答 (NACK)
 * @note   在发送完一个字节后调用，若超时未收到应答则返回 NACK
 *         超时时间由 I2C_ACK_TIMEOUT_US 宏定义（默认 1000us）
 */
uint8_t Soft_I2C_WaitAck(void);

/**
 * @brief  发送 ACK 应答信号
 * @param  无
 * @retval 无
 * @note   在接收完一个字节（非最后一字节）后调用，通知从机继续发送
 */
void Soft_I2C_Ack(void);

/**
 * @brief  发送 NACK 非应答信号
 * @param  无
 * @retval 无
 * @note   在接收完最后一个字节后调用，通知从机停止发送
 */
void Soft_I2C_NAck(void);

#endif /* __SOFT_I2C_H */

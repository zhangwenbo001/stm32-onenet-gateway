/**
 ****************************************************************************************************
 * @file        freertos_demo.h
 * @version     V1.0
 * @date        2026-06-10
 * @brief       FreeRTOS 多任务物联网终端 — 对外接口头文件
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6)
 * 库       : STM32F1xx HAL 库 + FreeRTOS V10.4+
 *
 * 本文件声明:
 *   — freertos_demo() 初始化入口函数，由 main() 调用
 *   — 跨任务共享的全局变量（温湿度、传感器状态等），供其他模块读取
 *
 * 使用说明:
 *   1. 在 main.c 中调用 freertos_demo() 即可启动所有任务
 *   2. 其他模块（如 oled_app、onenet）可通过 extern 声明读取全局变量
 *   3. 全局变量采用单写多读模式，当前未加互斥锁
 *
 ****************************************************************************************************
 */

#ifndef __FREERTOS_DEMO_H
#define __FREERTOS_DEMO_H

#include <stdint.h>

extern uint8_t g_temperature;
extern uint8_t g_humidity;
extern uint8_t g_sensor_valid;

void freertos_demo(void);

#endif

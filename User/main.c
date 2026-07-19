/**
 ****************************************************************************************************
 * @file        main.c
 * @version     V2.1
 * @date        2026-06-16
 * @brief       FreeRTOS 智能物联网终端 — 主程序入口
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6 / 512KB Flash / 64KB SRAM)
 * 库       : STM32F1xx HAL 库 + FreeRTOS V10.4+
 * 编译器   : ARM Compiler 5 (AC5) / ARM Compiler 6 (AC6)
 *
 * 系统启动流程:
 *   1. HAL_Init()              — 初始化 HAL 库（配置 Flash 预取、SysTick）
 *   2. sys_stm32_clock_init()  — 系统时钟设为 72MHz (HSE 8MHz × PLL9)
 *   3. delay_init()            — 延时函数初始化（SysTick 1us 基准）
 *   4. usart_init(115200)      — 调试串口 USART1 初始化为 115200-8-N-1
 *   5. led_init()              — LED0(PB5) + LED1(PE5) GPIO 初始化
 *   6. key_init()              — KEY0(PE4) + KEY1(PE3) + WK_UP(PA0) 初始化
 *   7. my_mem_init(SRAMIN)     — 内部 SRAM 动态内存池初始化（40KB 分块管理）
 *   8. freertos_demo()         — 创建启动任务并移交调度器控制权
 *
 * 外设资源分配:
 *   USART1 (PA9/PA10)   — 调试日志输出 (printf 重定向)
 *   USART2 (PA2/PA3)    — ESP8266 WiFi 模块 (DMA + IDLE 循环接收)
 *   USART3 (PB10/PB11)  — 预留扩展串口
 *   I2C (PA5=SCL/PA7=SDA) — 软件模拟 I2C，挂载 SSD1306 OLED
 *   One-Wire (PG11)     — DHT11 温湿度传感器
 *
 * 内存布局:
 *   FreeRTOS 堆         — 20KB (heap_4.c)
 *   用户动态内存池       — 40KB (SRAMIN, 分块管理)
 *   剩余栈空间           — ~4KB (系统栈 + 中断栈)
 *
 * 编译说明:
 *   1. 确保 FreeRTOSConfig.h 中 configTICK_RATE_HZ = 1000
 *   2. 确保 system_stm32f1xx.c 中 SystemCoreClock 正确反映实际频率
 *   3. 使用 ARM Compiler 5 时需在 Target 选项中选中 "Use MicroLIB"
 *
 * @note   本工程基于正点原子 STM32F103 精英版 HAL 库例程改造，将原自定义
 *         调度器替换为 FreeRTOS 实时操作系统
 * @note   main() 函数不再包含 while(1) 死循环，控制权交由 FreeRTOS 调度器
 ****************************************************************************************************
 */

#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/usart/usart.h"
#include "./SYSTEM/delay/delay.h"
#include "./BSP/LED/led.h"
#include "./BSP/KEY/key.h"
#include "./MALLOC/malloc.h"
#include "freertos_demo.h"

/**
 * @brief       系统主函数 — 硬件初始化后启动 FreeRTOS 调度器
 * @param       无
 * @retval      永不返回（调度器接管控制权）
 * @note        本函数执行一次性硬件初始化，随后创建启动任务并启动调度器。
 *              所有应用逻辑在 FreeRTOS 任务中运行，main() 不再拥有控制权。
 */
int main(void)
{
    HAL_Init();                         /* 初始化 HAL 库（Flash 预取 + SysTick 配置） */
    sys_stm32_clock_init(RCC_PLL_MUL9); /* 配置系统时钟为 72MHz (HSE 8MHz /1 ×9) */
    delay_init(72);                     /* 延时函数初始化（SysTick 72MHz 基准，1us 精度） */
    usart_init(115200);                 /* 调试串口初始化：USART1, 115200-8-N-1 */
    led_init();                         /* 初始化 LED (PB5, PE5，低电平点亮) */
    key_init();                         /* 初始化按键 (PE4, PE3, PA0，按下为低电平) */
    my_mem_init(SRAMIN);                /* 初始化内部 SRAM 动态内存池 (40KB, 32B/块) */

    freertos_demo();                    /* 创建 FreeRTOS 启动任务并移交调度器 */
}

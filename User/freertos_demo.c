/**
 ****************************************************************************************************
 * @file        freertos_demo.c
 * @version     V2.1
 * @date        2026-06-16
 * @brief       FreeRTOS 多任务物联网终端 — 任务定义与实现
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6, Cortex-M3, 72MHz)
 * 库       : STM32F1xx HAL 库 + FreeRTOS V10.4+ (抢占式调度)
 *
 * ┌─────────────────────────────────────────────────────────────┐
 * │                       任务拓扑 (Task Topology)               │
 * ├──────────────┬────┬───────┬─────────┬───────────────────────┤
 * │ 任务名        │ 优先级 │  栈(字) │  周期(ms) │ 功能                │
 * ├──────────────┼────┼───────┼─────────┼───────────────────────┤
 * │ start_task   │ 1  │    128 │   一次性   │ 创建子任务后自杀       │
 * │ sensor_task  │ 4  │    256 │      1000 │ DHT11 温湿度采集       │
 * │ led_task     │ 3  │    128 │       100 │ 按键扫描 + LED状态更新  │
 * │ comm_task    │ 2  │    128 │       200 │ 系统监控 + 串口心跳     │
 * │ error_task   │ 1  │    128 │       500 │ 传感器故障诊断          │
 * │ oled_disp    │ 3  │    256 │       200 │ SSD1306 OLED 页面刷新   │
 * │ net_task     │ 1  │    384 │       200 │ WiFi + NTP + OneNET物联网│
 * └──────────────┴────┴───────┴─────────┴───────────────────────┘
 *
 * ┌─────────────────────────────────────────────────────────────┐
 * │                       数据流 (Data Flow)                     │
 * ├─────────────────────────────────────────────────────────────┤
 * │ DHT11 ──> sensor_task ──> g_temperature/humidity ──> oled_disp
 * │                          └─> g_temperature/humidity ──> net_task (MQTT上报)
 * │ 按键 ──> led_task ──> OLED_APP_NextPage() ──> oled_disp
 * │                   └─> g_weather_refresh ──> net_task (天气刷新)
 * │ WiFi ──> net_task ──> OLED_APP_SetWiFiStatus/IP/Clock/Weather ──> oled_disp
 * └─────────────────────────────────────────────────────────────┘
 *
 * 全局变量（跨任务共享，非原子访问，临界区保护待完善）:
 *   g_temperature      — 当前温度值 ( °C，由 sensor_task 写入）
 *   g_humidity         — 当前湿度值 ( %RH，由 sensor_task 写入）
 *   g_sensor_valid     — 传感器数据有效标志 (1=有效, 0=故障)
 *   g_weather_refresh  — 手动天气刷新请求标志 (led_task 置1, net_task 清零)
 *
 * 任务间通信方式:
 *   — 全局变量 (无锁，单写多读模式) : g_temperature, g_humidity, g_sensor_valid
 *   — 标志位触发 (无锁)             : g_weather_refresh
 *   — 函数调用封装 (OLED_APP_*)      : OLED 显示模块状态更新
 *
 * 按键功能映射:
 *   KEY0  (PE4, 低电平触发) — OLED 显示页面循环切换 (0→1→2→0...)
 *   KEY1  (PE3, 低电平触发) — LED1 翻转 (ON ↔ OFF)
 *   WK_UP (PA0, 高电平触发) — 触发天气数据手动刷新 (通过 OneNET)
 *
 * 内存估算:
 *   总任务栈 = (128+256+128+128+128+256+384)×4 = 5632 字节
 *   FreeRTOS 堆  = 20KB (heap_4.c)
 *   总 SRAM 占用 ≈ 5.5KB(栈) + 20KB(堆) + 40KB(用户池) ≈ 65.5KB (64KB SRAM下紧张)
 *
 * 修改历史:
 *   V1.0 20260610  首次发布：基于原自定义调度器移植至 FreeRTOS
 *   V1.1 20260610  调整优先级：sensor_task 提升至 P4 保证采样实时性
 *   V2.0 20260615  新增 oled_disp 任务、net_task 任务 (WiFi+NTP+OneNET)
 *   V2.1 20260616  net_task 整合天气获取，增加 WK_UP 手动刷新功能
 *
 ****************************************************************************************************
 */

#include "freertos_demo.h"
#include "./SYSTEM/usart/usart.h"
#include "./BSP/LED/led.h"
#include "./BSP/KEY/key.h"
#include "dht11.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include "oled_app.h"
#include "esp8266.h"
#include "onenet.h"
#include "FreeRTOS.h"
#include "task.h"
#include "app_secrets.h"
#include <string.h>

/*============================================================================*/
/* 任务栈 / 优先级                                                             */
/*============================================================================*/

#define START_TASK_STACK    128
#define SENSOR_TASK_STACK   256
#define LED_TASK_STACK      128
#define COMM_TASK_STACK     128
#define ERROR_TASK_STACK    128
#define OLED_DISP_STACK     256
#define NET_TASK_STACK      384

#define START_TASK_PRIO      1
#define SENSOR_TASK_PRIO     4
#define LED_TASK_PRIO        3
#define COMM_TASK_PRIO       2
#define ERROR_TASK_PRIO      1
#define OLED_DISP_PRIO       3
#define NET_TASK_PRIO        1

/*============================================================================*/
/* 任务句柄                                                                   */
/*============================================================================*/

TaskHandle_t StartTask_Handler;
TaskHandle_t SensorTask_Handler;
TaskHandle_t LedTask_Handler;
TaskHandle_t CommTask_Handler;
TaskHandle_t ErrorTask_Handler;
TaskHandle_t OledDispTask_Handler;
TaskHandle_t NetTask_Handler;

/*============================================================================*/
/* 全局变量 (跨任务共享)                                                       */
/*============================================================================*/

uint8_t  g_temperature  = 0;
uint8_t  g_humidity     = 0;
uint8_t  g_sensor_valid = 0;
uint8_t  g_weather_refresh = 0;

/*============================================================================*/
/* 任务函数原型                                                               */
/*============================================================================*/

void start_task (void *pvParameters);
void sensor_task(void *pvParameters);
void led_task   (void *pvParameters);
void comm_task  (void *pvParameters);
void error_task (void *pvParameters);
void oled_disp_task(void *pvParameters);
void net_task   (void *pvParameters);

/*============================================================================*/
/* FreeRTOS 入口                                                              */
/*============================================================================*/

void freertos_demo(void)
{
    xTaskCreate(start_task, "start_task", START_TASK_STACK,
                NULL, START_TASK_PRIO, &StartTask_Handler);
    vTaskStartScheduler();
}

/*============================================================================*/
/* 启动任务 — 创建 5 个子任务后自杀                                           */
/*============================================================================*/

void start_task(void *pvParameters)
{
    taskENTER_CRITICAL();

    if (xTaskCreate(sensor_task, "sensor_task", SENSOR_TASK_STACK, NULL,
                    SENSOR_TASK_PRIO, &SensorTask_Handler) != pdPASS)
        printf("[FATAL] sensor_task create failed\r\n");
    if (xTaskCreate(led_task,    "led_task",    LED_TASK_STACK,    NULL,
                    LED_TASK_PRIO,    &LedTask_Handler) != pdPASS)
        printf("[FATAL] led_task create failed\r\n");
    if (xTaskCreate(comm_task,   "comm_task",   COMM_TASK_STACK,   NULL,
                    COMM_TASK_PRIO,   &CommTask_Handler) != pdPASS)
        printf("[FATAL] comm_task create failed\r\n");
    if (xTaskCreate(error_task,  "error_task",  ERROR_TASK_STACK,  NULL,
                    ERROR_TASK_PRIO,  &ErrorTask_Handler) != pdPASS)
        printf("[FATAL] error_task create failed\r\n");

    if (xTaskCreate(oled_disp_task, "oled_disp", OLED_DISP_STACK, NULL,
                    OLED_DISP_PRIO, &OledDispTask_Handler) != pdPASS)
        printf("[FATAL] oled_disp_task create failed\r\n");

    if (xTaskCreate(net_task, "net_task", NET_TASK_STACK, NULL,
                    NET_TASK_PRIO, &NetTask_Handler) != pdPASS)
        printf("[FATAL] net_task create failed\r\n");

    vTaskDelete(StartTask_Handler);
    taskEXIT_CRITICAL();
}

/*==========================================================================*/
/* 任务2 — 传感器 (P4, 1000ms)                                              */
/*==========================================================================*/

void sensor_task(void *pvParameters)
{
    uint8_t t, h;

    DHT11_Init();
    printf("[Sensor] Init OK\r\n");

    while (1)
    {
        if (DHT11_ReadData(&t, &h))
        {
            g_temperature  = t;
            g_humidity     = h;
            g_sensor_valid = 1;
            OLED_APP_SetTempHumidity(t, h);
            // printf("[Sensor] T=%dC H=%d%%\r\n", t, h);
        }
        else
        {
            g_sensor_valid = 0;
            printf("[Sensor] Read FAILED\r\n");
        }

        vTaskDelay(1000);
    }
}

/*==========================================================================*/
/* 任务3 — LED + 按键 (P3, 100ms)                                           */
/*==========================================================================*/

void led_task(void *pvParameters)
{
    uint8_t key;
    uint8_t led0_on, led1_on;

    printf("[LED] Init OK\r\n");

    while (1)
    {
        key = key_scan(0);

        if (key == KEY0_PRES)
        {
            OLED_APP_NextPage();
            printf("[LED] KEY0 -> OLED page %d\r\n", OLED_APP_GetPage());
        }
        else if (key == KEY1_PRES)
        {
            LED1_TOGGLE();
            printf("[LED] KEY1 -> LED1 toggle\r\n");
        }
        else if (key == WKUP_PRES)
        {
            g_weather_refresh = 1;
            printf("[LED] WKUP -> weather refresh requested\r\n");
        }

        led0_on = (HAL_GPIO_ReadPin(LED0_GPIO_PORT, LED0_GPIO_PIN) == GPIO_PIN_RESET) ? 1 : 0;
        led1_on = (HAL_GPIO_ReadPin(LED1_GPIO_PORT, LED1_GPIO_PIN) == GPIO_PIN_RESET) ? 1 : 0;
        OLED_APP_SetLEDStatus(led0_on, led1_on);

        vTaskDelay(100);
    }
}

/*==========================================================================*/
/* 任务4 — 通信维护 (P2, 200ms)                                             */
/*==========================================================================*/

void comm_task(void *pvParameters)
{
    static uint32_t tick = 0;

    printf("[Comm] Init OK\r\n");

    while (1)
    {
        if (++tick % 5 == 0)            /* 每 1 秒输出一次状态行 */
        {
            printf("[Comm] uptime=%lus, sensor=%s\r\n",
                   tick / 5,
                   g_sensor_valid ? "OK" : "NO");
            OLED_APP_SetUptime(tick / 5);
            OLED_APP_SetFreeHeap(xPortGetFreeHeapSize());
        }

        vTaskDelay(200);
    }
}

/*==========================================================================*/
/* 任务5 — 错误监控 (P1, 500ms)  ◆ 传感器故障检测                           */
/*==========================================================================*/

void error_task(void *pvParameters)
{
    static uint32_t s_tick = 0;

    printf("[Error] Init OK\r\n");

    while (1)
    {
        s_tick++;

        /* 每 10 秒检查一次传感器状态 */
        if (s_tick % 20 == 0 && !g_sensor_valid)
        {
            printf("[Error] Sensor fault detected\r\n");
        }

        vTaskDelay(500);
    }
}

/*==========================================================================*/
/* OLED 显示任务 (P3, 256W, 200ms)  按KEY1切换页面                          */
/*==========================================================================*/

void oled_disp_task(void *pvParameters)
{
    OLED_APP_Init();
    printf("[OLED] APP Init OK\r\n");

    while (1)
    {
        OLED_APP_Update();
        vTaskDelay(200);
    }
}

/*==========================================================================*/
/* 网络通信任务 (P1, 384W, 200ms)  WiFi + NTP + OneNET + 数据上报         */
/*==========================================================================*/

void net_task(void *pvParameters)
{
    uint8_t h, m, s, y, mo, d;
    char ip[24];
    uint32_t base_sec = 0;

    /* 等待系统稳定 */
    vTaskDelay(pdMS_TO_TICKS(5000));

retry_esp8266:
    /* 1. 初始化 ESP8266 */
    printf("[NET] ESP8266 initializing...\r\n");
    if (ESP8266_Init() != ESP8266_OK)
    {
        printf("[NET] ESP8266 Init FAILED, retrying...\r\n");
        ESP8266_Reset();
        vTaskDelay(pdMS_TO_TICKS(3000));
        ESP8266_ClearRxBuf();
        if (ESP8266_Init() != ESP8266_OK)
        {
            printf("[NET] ESP8266 Init FAILED, will retry in 10s\r\n");
            vTaskDelay(pdMS_TO_TICKS(10000));
            goto retry_esp8266;
        }
    }
    printf("[NET] ESP8266 Init OK\r\n");

    /* 2. 连接 WiFi */
    printf("[NET] Connecting WiFi...\r\n");
    if (ESP8266_ConnectWiFi(WIFI_SSID, WIFI_PASSWORD) != ESP8266_OK)
    {
        printf("[NET] WiFi Connect FAILED, will retry in 10s\r\n");
        vTaskDelay(pdMS_TO_TICKS(10000));
        goto retry_esp8266;
    }
    printf("[NET] WiFi Connected\r\n");
    OLED_APP_SetWiFiStatus(1);

    /* 3. 获取IP地址 */
    if (ESP8266_GetIP(ip, sizeof(ip)) == ESP8266_OK)
    {
        OLED_APP_SetIP(ip);
        printf("[NET] IP: %s\r\n", ip);
    }

    /* NTP time sync — 拼多多 API (HTTP) */
    {
        uint8_t ntp_ok = 0;
        uint8_t retry = 0;
        vTaskDelay(pdMS_TO_TICKS(2000));

        while (retry < 3)
        {
            if (ESP8266_GetTimePDD(&h, &m, &s, &y, &mo, &d) == ESP8266_OK)
            {
                ntp_ok = 1;
                printf("[NET] NTP Time: %02d:%02d:%02d\r\n", h, m, s);
                break;
            }
            printf("[NET] NTP retry %d...\r\n", ++retry);
            vTaskDelay(pdMS_TO_TICKS(2000));
        }

        if (ntp_ok)
        {
            base_sec = (uint32_t)h * 3600 + (uint32_t)m * 60 + s;
            OLED_APP_SetClock(h, m, s);
        }
        else
        {
            printf("[NET] NTP FAILED, clock starts at 00:00\r\n");
        }

        /* 获取天气（wttr.in API） */
        {
            char city[16] = "--";
            char desc[16] = "--";
            int8_t w_temp = 0;
            if (ESP8266_GetWeather(city, sizeof(city), desc, sizeof(desc), &w_temp) == ESP8266_OK)
            {
                OLED_APP_SetWeather(city, desc, w_temp);
            }
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

retry_onenet:
    /* 4. 连接 OneNET TCP 服务器（加固：确保非透传模式） */
    printf("[NET] Connecting OneNET TCP...\r\n");
    ESP8266_SendCmd("AT+CIPMODE=0\r\n", "OK", 2000);
    ESP8266_ClearRxBuf();
    if (ESP8266_TCPConnect(ONENET_MQTT_SERVER, ONENET_MQTT_PORT) != ESP8266_OK)
    {
        printf("[NET] TCP Connect FAILED, will retry in 10s\r\n");
        vTaskDelay(pdMS_TO_TICKS(10000));
        goto retry_onenet;
    }
    printf("[NET] TCP Connected\r\n");

    /* 5. 初始化 OneNET (MQTT连接+订阅) */
    if (OneNET_Init() != ONENET_OK)
    {
        printf("[NET] OneNET Init FAILED, will retry in 10s\r\n");
        ESP8266_TCPClose();
        vTaskDelay(pdMS_TO_TICKS(10000));
        goto retry_onenet;
    }
    printf("[NET] OneNET Online!\r\n");

    OLED_APP_SetOneNETStatus(1);

    /* 上报 LED 初始状态 */
    OneNET_SendLEDStatus(0);
    vTaskDelay(pdMS_TO_TICKS(100));
    OneNET_CheckReceive();

    /* 6. 主循环：200ms 轮询，先收后发 */
    {
        uint32_t tick = 0;

        while (1)
        {
            /* 先检查属性设置指令，避免被后续发送操作清缓冲区 */
            OneNET_CheckReceive();

            /* WK_UP 按键触发天气刷新 */
            if (g_weather_refresh)
            {
                g_weather_refresh = 0;
                printf("[NET] Weather refresh triggered by WK_UP...\r\n");

                ESP8266_TCPClose();
                vTaskDelay(pdMS_TO_TICKS(1000));
                ESP8266_ClearRxBuf();

                {
                    char city[16];
                    char desc[16];
                    int8_t w_temp = 0;
                    if (ESP8266_GetWeather(city, sizeof(city), desc, sizeof(desc), &w_temp) == ESP8266_OK)
                        OLED_APP_SetWeather(city, desc, w_temp);
                }

                /* 重新连接 OneNET */
                ESP8266_ClearRxBuf();
                if (ESP8266_TCPConnect(ONENET_MQTT_SERVER, ONENET_MQTT_PORT) != ESP8266_OK)
                {
                    printf("[NET] weather refresh: TCP reconnect FAILED\r\n");
                    goto retry_onenet;
                }
                if (OneNET_Init() != ONENET_OK)
                {
                    printf("[NET] weather refresh: OneNET reconnect FAILED\r\n");
                    ESP8266_TCPClose();
                    goto retry_onenet;
                }
                OLED_APP_SetOneNETStatus(1);
                printf("[NET] OneNET reconnected after weather\r\n");
                OneNET_SendLEDStatus(0);
                vTaskDelay(pdMS_TO_TICKS(100));
                OneNET_CheckReceive();
                tick = 0;
            }

            tick++;

            /* 每秒更新时钟 (NTP 同步后) */
            if (tick % 5 == 0)
            {
                uint32_t now = base_sec + tick / 5;
                OLED_APP_SetClock((now / 3600) % 24,
                                  (now % 3600) / 60,
                                   now % 60);
            }

            /* 每 10 秒上报一次温湿度 */
            if (tick % 50 == 0)
            {
                if (g_sensor_valid)
                {
                    if (OneNET_SendData(g_temperature, g_humidity) == ONENET_OK)
                    {
                        printf("[NET] Data uploaded: T=%dC H=%d%%\r\n", g_temperature, g_humidity);
                    }
                }
            }

            /* 每 30 秒发送心跳 (tick%150, 150×200ms=30s) */
            if (tick % 150 == 0)
            {
                OneNET_Ping();
            }

            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
}

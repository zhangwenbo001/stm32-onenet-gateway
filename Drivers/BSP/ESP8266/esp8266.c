/**
 ****************************************************************************************************
 * @file        esp8266.c
 * @version     V1.0
 * @date        2026-06-16
 * @brief       ESP8266 WiFi 模块 AT 指令驱动 — HAL + FreeRTOS 版
 * @license     Copyright (c) 2026
 ****************************************************************************************************
 * @attention
 *
 * 实验平台 : 正点原子 STM32F103 精英版 V2 (STM32F103ZET6, 72MHz)
 * 库       : STM32F1xx HAL 库 + FreeRTOS V10.4+
 * 接口     : USART2 (PA2=TX, PA3=RX), 115200-8-N-1, DMA+IDLE 循环接收
 * 固件     : AirKiss AT 固件 (airkiss_esp_touch_integer_1222.bin)
 *
 * 驱动架构:
 *   本驱动基于 USART2 的 DMA 循环接收 + UART IDLE 帧检测机制，实现了
 *   非阻塞的 AT 指令收发框架。所有 AT 指令通过 ESP8266_SendCmd() 发送，
 *   在接收缓冲区中搜索预期响应（如 "OK"、"ERROR"），超时或匹配后返回。
 *
 * ┌──────────────────────────────────────────────────────────────┐
 * │                     通信层次结构                              │
 * ├──────────────────────────────────────────────────────────────┤
 * │ 应用层 (net_task)         ← 调用 ESP8266_* 高层 API           │
 * │ 本驱动层 (esp8266.c)       ← AT 指令构造/响应解析/协议封装      │
 * │ USART2 驱动层 (usart2.c)   ← DMA+IDLE 收发 / 环形缓冲区         │
 * │ HAL 层 (stm32f1xx_hal_*)  ← 硬件抽象                          │
 * └──────────────────────────────────────────────────────────────┘
 *
 * 主要功能:
 *   — WiFi 连接管理  : ESP8266_ConnectWiFi / ESP8266_DisconnectWiFi
 *   — TCP 客户端     : ESP8266_TCPConnect / ESP8266_TCPSend / ESP8266_TCPClose
 *   — HTTP GET 请求  : ESP8266_HTTPGet (通过 TCP 发送 HTTP 请求)
 *   — NTP 时间同步   : ESP8266_GetTimePDD (通过拼多多 API 获取 UTC+8 时间)
 *   — 天气数据获取   : ESP8266_GetWeather (通过 wttr.in API)
 *   — 底 层 AT 指令  : ESP8266_SendCmd / ESP8266_ClearRxBuf / ESP8266_GetRxBuf
 *
 * 关键设计:
 *   — 所有阻塞等待使用 vTaskDelay() 而非 busy-wait
 *   — 接收缓冲区 512 字节，满足最大 HTTP 响应需求
 *   — ESP8266_GetTimePDD() 通过拼多多 HTTP API 获取北京时间，重试 3 次
 *   — ESP8266_GetWeather() 调用前会断开当前 TCP 连接，完成后需重新连接
 *
 * @note   天气 API 访问期间 TCP 会断开，上层需重新建立 OneNET 连接
 * @note   ESP8266 响应解析依赖尾部的 "\r\nOK\r\n" 标识，非标准响应可能失败
 * @note   发送数据前应确认 ESP8266 处于非透传模式 (AT+CIPMODE=0)
 ****************************************************************************************************
 */

#include "esp8266.h"
#include "usart2.h"
#include "./SYSTEM/delay/delay.h"
#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "stm32f1xx_hal.h"

/*==============================================================================
 * 内部变量
 *==============================================================================*/

static char  g_esp8266_rx_buf[ESP8266_RX_BUF_SIZE];
static uint16_t g_esp8266_rx_index = 0;

/*==============================================================================
 * USART2 接收回调（由 HAL_UART_RxCpltCallback 中的 USART2 分支调用）
 *==============================================================================*/

static void ESP8266_RxCallback(uint8_t data)
{
    if (g_esp8266_rx_index < ESP8266_RX_BUF_SIZE - 1)
    {
        g_esp8266_rx_buf[g_esp8266_rx_index++] = (char)data;
        g_esp8266_rx_buf[g_esp8266_rx_index] = '\0';
    }
}

/*==============================================================================
 * 内部函数
 *==============================================================================*/

static uint8_t ESP8266_WaitResponse(const char *expect, uint32_t timeout_ms)
{
    uint32_t tick_start = xTaskGetTickCount();
    uint32_t tick_now;
    uint32_t timeout_ticks = (timeout_ms + portTICK_PERIOD_MS - 1) / portTICK_PERIOD_MS;

    while (1)
    {
        tick_now = xTaskGetTickCount();
        if ((tick_now - tick_start) >= timeout_ticks)
        {
            return ESP8266_TIMEOUT;
        }

        if (strstr(g_esp8266_rx_buf, expect) != NULL)
        {
            return ESP8266_OK;
        }

        if (strstr(g_esp8266_rx_buf, "ERROR") != NULL ||
            strstr(g_esp8266_rx_buf, "FAIL") != NULL)
        {
            return ESP8266_FAIL;
        }

        vTaskDelay(10);
    }
}

/*==============================================================================
 * 公开函数
 *==============================================================================*/

void ESP8266_ClearRxBuf(void)
{
    memset(g_esp8266_rx_buf, 0, ESP8266_RX_BUF_SIZE);
    g_esp8266_rx_index = 0;
}

char *ESP8266_GetRxBuf(void)
{
    return g_esp8266_rx_buf;
}

/**
 * @brief  发送 AT 指令并等待预期响应
 * @param  cmd        : AT 指令字符串（含 \r\n）
 * @param  expect     : 预期响应字符串（如 "OK"）
 * @param  timeout_ms : 超时时间（毫秒）
 * @return ESP8266_OK / ESP8266_FAIL / ESP8266_TIMEOUT
 */
uint8_t ESP8266_SendCmd(const char *cmd, const char *expect, uint32_t timeout_ms)
{
    ESP8266_ClearRxBuf();
    USART2_SendString((uint8_t *)cmd);
    return ESP8266_WaitResponse(expect, timeout_ms);
}

/**
 * @brief  初始化 ESP8266 模块
 * @return ESP8266_OK = 成功, 其他 = 失败
 *
 * 流程:
 *   1. 初始化 USART2 (115200)
 *   2. 注册接收回调
 *   3. 发送 AT 测试指令
 *   4. 设置 Station 模式
 */
uint8_t ESP8266_Init(void)
{
    USART2_Init(115200);
    USART2_SetRxCallback(ESP8266_RxCallback);

    printf("[ESP] USART2.SR=0x%04X  CR1=0x%04X\r\n",
           (uint16_t)(USART2->SR), (uint16_t)(USART2->CR1));

    delay_ms(2000);

    ESP8266_ClearRxBuf();

    uint8_t at_ok = 0;
    for (uint8_t retry = 3; retry > 0; retry--)
    {
        printf("[ESP] AT attempt %d... sr=0x%04X  cr1=0x%04X\r\n", retry,
               (uint16_t)(USART2->SR), (uint16_t)(USART2->CR1));
        if (ESP8266_SendCmd("AT\r\n", "OK", 3000) == ESP8266_OK)
        {
            at_ok = 1;
            printf("[ESP] AT OK\r\n");
            break;
        }
        printf("[ESP] AT failed, rx: %s  sr=0x%04X  cr1=0x%04X\r\n",
               ESP8266_GetRxBuf(),
               (uint16_t)(USART2->SR), (uint16_t)(USART2->CR1));
        if (retry > 1) delay_ms(500);
    }
    if (!at_ok) return ESP8266_FAIL;

    if (ESP8266_SetMode(1) != ESP8266_OK)
    {
        return ESP8266_FAIL;
    }

    return ESP8266_OK;
}

/**
 * @brief  复位 ESP8266 模块
 */
uint8_t ESP8266_Reset(void)
{
    if (ESP8266_SendCmd("AT+RST\r\n", "OK", 3000) != ESP8266_OK)
    {
        return ESP8266_FAIL;
    }
    delay_ms(2000);
    return ESP8266_OK;
}

/**
 * @brief  设置 WiFi 模式
 * @param  mode : 1=Station, 2=SoftAP, 3=Station+SoftAP
 */
uint8_t ESP8266_SetMode(uint8_t mode)
{
    char cmd[32];
    sprintf(cmd, "AT+CWMODE=%d\r\n", mode);
    return ESP8266_SendCmd(cmd, "OK", 2000);
}

/**
 * @brief  连接 WiFi 热点
 * @param  ssid     : WiFi 名称
 * @param  password : WiFi 密码
 * @return ESP8266_OK / ESP8266_FAIL / ESP8266_TIMEOUT
 */
uint8_t ESP8266_ConnectWiFi(const char *ssid, const char *password)
{
    char cmd[128];

    /* 先断开已有 WiFi 连接，避免冲突 */
    ESP8266_SendCmd("AT+CWQAP\r\n", "OK", 2000);
    vTaskDelay(pdMS_TO_TICKS(500));

    ESP8266_ClearRxBuf();
    sprintf(cmd, "AT+CWJAP=\"%s\",\"%s\"\r\n", ssid, password);

    if (ESP8266_SendCmd(cmd, "WIFI GOT IP", 15000) != ESP8266_OK)
    {
        printf("[WiFi] CWJAP failed, rx: %s\r\n", ESP8266_GetRxBuf());
        if (strstr(g_esp8266_rx_buf, "OK") != NULL)
        {
            return ESP8266_OK;
        }
        return ESP8266_FAIL;
    }

    return ESP8266_OK;
}

/**
 * @brief  断开 WiFi 连接
 */
uint8_t ESP8266_DisconnectWiFi(void)
{
    return ESP8266_SendCmd("AT+CWQAP\r\n", "OK", 5000);
}

/**
 * @brief  获取本机 IP 地址
 * @param  ip_buf  : 存放 IP 字符串的缓冲区
 * @param  buf_len : 缓冲区大小
 * @return ESP8266_OK = 成功
 */
uint8_t ESP8266_GetIP(char *ip_buf, uint8_t buf_len)
{
    uint8_t retry = 5;

    while (retry--)
    {
        ESP8266_ClearRxBuf();
        USART2_SendString((uint8_t *)"AT+CIFSR\r\n");
        delay_ms(1000);

        char *p = strstr(g_esp8266_rx_buf, "STAIP,");
        if (p != NULL)
        {
            p = strchr(p, '\"');
            if (p == NULL) continue;
            p++;
            char *end = strchr(p, '\"');
            if (end == NULL || (end - p) >= buf_len) continue;
            strncpy(ip_buf, p, end - p);
            ip_buf[end - p] = '\0';
            return ESP8266_OK;
        }
    }

    return ESP8266_FAIL;
}

/**
 * @brief  建立 TCP 连接
 * @param  host : 服务器地址（域名或 IP）
 * @param  port : 端口号
 */
uint8_t ESP8266_TCPConnect(const char *host, uint16_t port)
{
    char cmd[128];

    sprintf(cmd, "AT+CIPSTART=\"TCP\",\"%s\",%d\r\n", host, port);

    if (ESP8266_SendCmd(cmd, "CONNECT", 10000) != ESP8266_OK)
    {
        return ESP8266_FAIL;
    }

    return ESP8266_OK;
}

/**
 * @brief  通过已建立的 TCP 连接发送数据
 * @param  data : 数据缓冲区
 * @param  len  : 数据长度
 */
uint8_t ESP8266_TCPSend(const uint8_t *data, uint16_t len)
{
    char cmd[32];

    sprintf(cmd, "AT+CIPSEND=%d\r\n", len);

    uint8_t ret = ESP8266_SendCmd(cmd, ">", 5000);
    printf("[TCPSend] CIPSEND ret=%d, rx: %s\r\n", ret, ret != ESP8266_OK ? ESP8266_GetRxBuf() : "");
    if (ret != ESP8266_OK)
    {
        return ESP8266_FAIL;
    }

    vTaskDelay(pdMS_TO_TICKS(20));
    USART2_SendData(data, len);

    ret = ESP8266_WaitResponse("SEND OK", 5000);
    printf("[TCPSend] SEND OK ret=%d, rx: %s\r\n", ret, ret != ESP8266_OK ? ESP8266_GetRxBuf() : "");
    if (ret != ESP8266_OK)
    {
        return ESP8266_FAIL;
    }

    return ESP8266_OK;
}

/**
 * @brief  关闭 TCP 连接
 */
uint8_t ESP8266_TCPClose(void)
{
    return ESP8266_SendCmd("AT+CIPCLOSE\r\n", "CLOSED", 5000);
}

/*==============================================================================
 * HTTP GET (透传模式)
 *==============================================================================*/

static char g_http_response_buf[512];

uint8_t ESP8266_HTTPGet(const char *host, uint16_t port, const char *path, uint32_t timeout_ms)
{
    char request[256];
    uint16_t len;
    uint8_t  has_data = 0;
    uint8_t  tcp_ok  = 0;
    uint8_t  tmode_on = 0;

    sprintf(request, "GET %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n", path, host);
    len = strlen(request);

    ESP8266_ClearRxBuf();

    /* 1. TCP connect */
    if (ESP8266_TCPConnect(host, port) != ESP8266_OK)
        goto cleanup;
    tcp_ok = 1;

    /* 2. 进入透传模式 */
    if (ESP8266_SendCmd("AT+CIPMODE=1\r\n", "OK", 3000) != ESP8266_OK)
        goto cleanup;
    tmode_on = 1;

    /* 3. 开始透传发送 */
    if (ESP8266_SendCmd("AT+CIPSEND\r\n", ">", 3000) != ESP8266_OK)
        goto cleanup;

    /* 4. 发送 HTTP 请求 */
    ESP8266_ClearRxBuf();
    USART2_SendData((uint8_t *)request, len);

    /* 5. 等待响应数据到达 */
    {
        uint32_t tick_start = xTaskGetTickCount();
        uint32_t timeout_ticks = (timeout_ms + portTICK_PERIOD_MS - 1) / portTICK_PERIOD_MS;

        while (1)
        {
            if ((xTaskGetTickCount() - tick_start) >= timeout_ticks)
                break;
            if (g_esp8266_rx_index > 20)
            {
                /* 数据开始到达，额外等 3 秒确保完整响应收完 */
                uint32_t extra_start = xTaskGetTickCount();
                uint32_t extra_ticks = (3000 + portTICK_PERIOD_MS - 1) / portTICK_PERIOD_MS;
                has_data = 1;
                while ((xTaskGetTickCount() - extra_start) < extra_ticks)
                {
                    vTaskDelay(50);
                }
                break;
            }
            vTaskDelay(10);
        }
    }

    /* 保存响应数据 */
    if (has_data)
    {
        uint16_t copy_len = (g_esp8266_rx_index < 511) ? g_esp8266_rx_index : 511;
        memcpy(g_http_response_buf, g_esp8266_rx_buf, copy_len);
        g_http_response_buf[copy_len] = '\0';
    }

cleanup:
    /* 退出透传模式：空闲 2s → +++ → 等 1.5s → CIPCLOSE → CIPMODE=0 */
    {
        uint8_t retry;
        vTaskDelay(pdMS_TO_TICKS(2000));
        USART2_SendData((uint8_t *)"+++", 3);
        vTaskDelay(pdMS_TO_TICKS(1500));

        if (tcp_ok)
            ESP8266_SendCmd("AT+CIPCLOSE\r\n", "CLOSED", 3000);

        for (retry = 0; retry < 3; retry++)
        {
            if (ESP8266_SendCmd("AT+CIPMODE=0\r\n", "OK", 2000) == ESP8266_OK)
                break;
            vTaskDelay(pdMS_TO_TICKS(500));
        }

        /* 验证退出透传：发一个 AT 确保响应正常 */
        ESP8266_SendCmd("AT\r\n", "OK", 2000);
    }

    /* 恢复响应数据 */
    if (has_data)
    {
        strcpy(g_esp8266_rx_buf, g_http_response_buf);
        g_esp8266_rx_index = strlen(g_http_response_buf);
    }

    return has_data ? ESP8266_OK : ESP8266_FAIL;
}

/*==============================================================================
 * 从响应中提取 JSON 字符串值（辅助函数）
 * 查找 key" 后的第一个 "value"
 *==============================================================================*/

static uint8_t ESP8266_ExtractStr(const char *key, char *out, uint8_t out_len)
{
    char *p = strstr(g_esp8266_rx_buf, key);
    if (p == NULL) return ESP8266_FAIL;

    p = strchr(p, '\"');
    if (p == NULL) return ESP8266_FAIL;
    p++;

    char *end = strchr(p, '\"');
    if (end == NULL || (end - p) >= out_len) return ESP8266_FAIL;

    strncpy(out, p, end - p);
    out[end - p] = '\0';
    return ESP8266_OK;
}

static uint8_t ESP8266_ExtractInt(const char *key, int *val)
{
    char buf[16];
    if (ESP8266_ExtractStr(key, buf, sizeof(buf)) == ESP8266_OK)
    {
        *val = 0;
        int sign = 1;
        char *p = buf;
        if (*p == '-') { sign = -1; p++; }
        while (*p >= '0' && *p <= '9') *val = *val * 10 + (*p++ - '0');
        *val *= sign;
        return ESP8266_OK;
    }

    char *p = strstr(g_esp8266_rx_buf, key);
    if (p == NULL) return ESP8266_FAIL;
    p = strchr(p, ':');
    if (p == NULL) return ESP8266_FAIL;
    p++;
    while (*p == ' ') p++;
    if (*p == '\"') p++;
    *val = 0;
    int sign = 1;
    if (*p == '-') { sign = -1; p++; }
    while (*p >= '0' && *p <= '9') *val = *val * 10 + (*p++ - '0');
    *val *= sign;
    return ESP8266_OK;
}

/*==============================================================================
 * 时间获取（通过拼多多服务器 API）— 已验证可靠
 *==============================================================================
 * GET http://api.pinduoduo.com/api/server/_stm
 * 返回: {"server_time":1769838130084}  (Unix毫秒时间戳)
 *==============================================================================*/

uint8_t ESP8266_GetTimePDD(uint8_t *hour, uint8_t *min, uint8_t *sec,
                            uint8_t *year, uint8_t *month, uint8_t *day)
{
    long long timestamp_ms = 0;
    uint8_t y_temp, m_temp, d_temp, h_temp, mi_temp, s_temp;
    static const uint16_t days_in_month[] = {31,28,31,30,31,30,31,31,30,31,30,31};

    if (ESP8266_HTTPGet("api.pinduoduo.com", 80, "/api/server/_stm", 10000) != ESP8266_OK)
    {
        printf("[PDD] HTTP GET failed\r\n");
        return ESP8266_FAIL;
    }

    /* 手动解析 server_time (值太大，int 溢出) */
    {
        char *p = strstr(g_esp8266_rx_buf, "server_time");
        if (p == NULL) { printf("[PDD] server_time not found\r\n"); return ESP8266_FAIL; }
        p = strchr(p, ':');
        if (p == NULL) { printf("[PDD] colon not found\r\n"); return ESP8266_FAIL; }
        p++;
        while (*p == ' ' || *p == '"') p++;
        while (*p >= '0' && *p <= '9')
        {
            timestamp_ms = timestamp_ms * 10 + (*p - '0');
            p++;
        }
        if (timestamp_ms == 0) { printf("[PDD] timestamp=0\r\n"); return ESP8266_FAIL; }
    }

    /* 毫秒 → 秒，UTC+8 北京时间 */
    long long beijing_s = (timestamp_ms / 1000) + 28800;

    /* 从 Epoch (1970-01-01) 计算年月日 */
    {
        long long total_days_ll = beijing_s / 86400;
        long long remaining_sec_ll = beijing_s % 86400;

        h_temp  = (uint8_t)(remaining_sec_ll / 3600);
        mi_temp = (uint8_t)((remaining_sec_ll % 3600) / 60);
        s_temp  = (uint8_t)(remaining_sec_ll % 60);

        /* 从 1970-01-01 算起，年偏移=70 (1900+70=1970) */
        int y_temp_int = 70;
        while (1)
        {
            int year_days = ((y_temp_int % 4 == 0 && y_temp_int % 100 != 0) || (y_temp_int % 400 == 0)) ? 366 : 365;
            if (total_days_ll < year_days) break;
            total_days_ll -= year_days;
            y_temp_int++;
        }
        y_temp = (uint8_t)y_temp_int;

        m_temp = 1;
        {
            uint8_t is_leap = ((y_temp_int % 4 == 0 && y_temp_int % 100 != 0) || (y_temp_int % 400 == 0)) ? 1 : 0;
            while (m_temp <= 12)
            {
                uint16_t dim = days_in_month[m_temp - 1];
                if (m_temp == 2 && is_leap) dim = 29;
                if (total_days_ll < dim) break;
                total_days_ll -= dim;
                m_temp++;
            }
        }
        d_temp = (uint8_t)(total_days_ll + 1);
    }

    *hour  = h_temp;
    *min   = mi_temp;
    *sec   = s_temp;
    *year  = y_temp - 100;
    *month = m_temp;
    *day   = d_temp;
    printf("[PDD] GetTime OK: %02d:%02d:%02d\r\n", h_temp, mi_temp, s_temp);
    return ESP8266_OK;
}

/*==============================================================================
 * NTP 时间获取（通过苏宁时间API）— 已废弃，不再使用
 *==============================================================================
 * GET http://quan.suning.com/getSysTime.do
 * 返回: {"sysTime2":"2026-06-17 17:30:00","sysTime1":"20260617173000"}
 *==============================================================================*/

uint8_t ESP8266_GetTime(uint8_t *hour, uint8_t *min, uint8_t *sec,
                        uint8_t *year, uint8_t *month, uint8_t *day)
{
    char time_str[32];

    if (ESP8266_HTTPGet("quan.suning.com", 80, "/getSysTime.do", 10000) != ESP8266_OK)
    {
        return ESP8266_FAIL;
    }

    if (ESP8266_ExtractStr("sysTime2", time_str, sizeof(time_str)) != ESP8266_OK)
    {
        return ESP8266_FAIL;
    }

    sscanf(time_str, "%02hhu-%02hhu-%02hhu %02hhu:%02hhu:%02hhu",
           year, month, day, hour, min, sec);
    *year -= 2000;

    return ESP8266_OK;
}

/*==============================================================================
 * 天气获取（通过 wttr.in API）
 *==============================================================================
 * GET /zhengzhou?format=%C %t  → "Sunny 25"
 *==============================================================================*/
uint8_t ESP8266_GetWeather(char *city, uint8_t city_len,
                           char *desc, uint8_t desc_len, int8_t *temp)
{
    char *p;

    /* 城市固定为请求的 zhengzhou */
    strncpy(city, "Zhengzhou", city_len - 1);
    city[city_len - 1] = '\0';

    if (ESP8266_HTTPGet("wttr.in", 80,
        "/zhengzhou?format=%C+%t",
        10000) != ESP8266_OK)
    {
        printf("[WEA] HTTP GET failed\r\n");
        strncpy(desc, "--", desc_len - 1); desc[desc_len - 1] = '\0';
        *temp = 0;
        return ESP8266_FAIL;
    }

    /* 跳过 HTTP 头部 — 找最后一个 '+' 数字模式的行（真正的天气数据） */
    p = g_esp8266_rx_buf;
    {
        char *last_plus = NULL;
        char *scan = p;
        while (*scan)
        {
            if (*scan == '+' && (*(scan+1) >= '0' && *(scan+1) <= '9'))
                last_plus = scan;
            scan++;
        }
        if (last_plus)
        {
            /* 回溯到行首或空格 */
            p = last_plus;
            while (p > g_esp8266_rx_buf && *(p-1) != '\n' && *(p-1) != '\r')
                p--;
        }
        else
        {
            /* 尝试跳过头部到最后一行 */
            char *hdr_end = strstr(p, "\r\n\r\n");
            if (hdr_end) p = hdr_end + 4;
            else
            {
                hdr_end = strstr(p, "\n\n");
                if (hdr_end) p = hdr_end + 2;
            }
        }
        while (*p == ' ' || *p == '\r' || *p == '\n') p++;
        /* 跳过缓存控制、CORS 等残留头部行 */
        while (strncmp(p, "HTTP/", 5) == 0 || strncmp(p, "Access-", 7) == 0 ||
               strncmp(p, "Cache-", 6) == 0 || strncmp(p, "Content-", 8) == 0 ||
               strncmp(p, "Date:", 5) == 0 || strncmp(p, "Server:", 7) == 0)
        {
            p = strchr(p, '\n');
            if (p) p++; else break;
            while (*p == ' ' || *p == '\r' || *p == '\n') p++;
        }
    }

    printf("[WEA] raw body: \"%.30s\"\r\n", p);

    /* 提取天气描述：从开始到 + 或数字 */
    {
        uint8_t i = 0;
        while (*p && *p != '+' && !(*p >= '0' && *p <= '9') && *p != '-' && i < desc_len - 1)
        {
            if (*p != '\r' && *p != '\n') desc[i++] = *p;
            p++;
        }
        /* 如果描述被截断（buf 不够），跳过剩余直到 + */
        while (*p && *p != '+' && !(*p >= '0' && *p <= '9') && *p != '-') p++;
        while (i > 0 && desc[i-1] == ' ') i--;
        desc[i] = '\0';
    }

    /* 跳过 + */
    if (*p == '+') p++;

    /* 提取温度 */
    *temp = 0;
    {
        int sign = 1;
        if (*p == '-') { sign = -1; p++; }
        if (*p == '+') p++;
        while (*p >= '0' && *p <= '9') { *temp = *temp * 10 + (*p - '0'); p++; }
        *temp *= (int8_t)sign;
    }

    printf("[WEA] %s %s %dC\r\n", city, desc, *temp);
    return ESP8266_OK;
}

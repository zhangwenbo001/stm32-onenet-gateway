#include "onenet.h"
#include "mqtt.h"
#include "esp8266.h"
#include "./BSP/LED/led.h"
#include "./SYSTEM/delay/delay.h"
#include "FreeRTOS.h"
#include "task.h"
#include "freertos_demo.h"
#include "app_secrets.h"
#include <string.h>
#include <stdio.h>

static uint32_t g_msg_id = 0;

static void OneNET_GetMsgId(char *buf, uint8_t buf_len)
{
    g_msg_id++;
    snprintf(buf, buf_len, "%lu", g_msg_id);
}

/* 初始化 OneNET 连接 (物模型) */
uint8_t OneNET_Init(void)
{
    /* 1. MQTT 连接 */
    if (MQTT_Connect(ONENET_DEVICE_NAME, ONENET_PRODUCT_ID, ONENET_TOKEN) != MQTT_OK)
    {
        printf("[OneNET] MQTT Connect FAILED\r\n");
        return ONENET_ERROR;
    }
    printf("[OneNET] MQTT Connected\r\n");

    vTaskDelay(pdMS_TO_TICKS(200));

    /* 2. 订阅属性设置主题 (接收 APP 下发指令) */
    if (MQTT_Subscribe(ONENET_TOPIC_PROPERTY_SET, 1) != MQTT_OK)
    {
        printf("[OneNET] Subscribe SET FAILED\r\n");
        return ONENET_ERROR;
    }
    printf("[OneNET] Subscribed: %s\r\n", ONENET_TOPIC_PROPERTY_SET);

    /* 3. 订阅属性获取主题 (响应平台查询) */
    if (MQTT_Subscribe(ONENET_TOPIC_PROPERTY_GET, 1) != MQTT_OK)
    {
        printf("[OneNET] Subscribe GET FAILED\r\n");
        return ONENET_ERROR;
    }
    printf("[OneNET] Subscribed: %s\r\n", ONENET_TOPIC_PROPERTY_GET);

    return ONENET_OK;
}

/* 发送温湿度数据 (物模型属性上报) */
uint8_t OneNET_SendData(uint8_t temperature, uint8_t humidity)
{
    char json[256];
    char msg_id[16];

    OneNET_GetMsgId(msg_id, sizeof(msg_id));

    snprintf(json, sizeof(json),
        "{"
        "\"id\":\"%s\","
        "\"version\":\"1.0\","
        "\"params\":{"
            "\"temp\":{\"value\":%d},"
            "\"shidu\":{\"value\":%d}"
        "}"
        "}",
        msg_id, temperature, humidity);

    return MQTT_PublishJson(ONENET_TOPIC_PROPERTY_POST, json, 1);
}

/* 发送 LED 状态 (物模型属性上报) */
uint8_t OneNET_SendLEDStatus(uint8_t status)
{
    char json[128];
    char msg_id[16];

    OneNET_GetMsgId(msg_id, sizeof(msg_id));

    snprintf(json, sizeof(json),
        "{"
        "\"id\":\"%s\","
        "\"version\":\"1.0\","
        "\"params\":{"
            "\"LED\":{\"value\":%s}"
        "}"
        "}",
        msg_id, status ? "true" : "false");

    return MQTT_PublishJson(ONENET_TOPIC_PROPERTY_POST, json, 1);
}

/* 属性设置响应 — 合并 LED 状态，免去单独的属性上报 */
void OneNET_SendPropertySetReply(const char *msg_id, uint8_t code, const char *msg, uint8_t led_state)
{
    char json[192];

    snprintf(json, sizeof(json),
        "{"
        "\"id\":\"%s\","
        "\"code\":%d,"
        "\"msg\":\"%s\","
        "\"data\":{"
            "\"LED\":{\"value\":%s}"
        "}"
        "}",
        msg_id, code, msg, led_state ? "true" : "false");

    MQTT_PublishJson(ONENET_TOPIC_PROPERTY_SET_REPLY, json, 1);
}

/* 属性获取响应 — 回复 temp/shidu/LED 当前值 */
void OneNET_SendPropertyGetReply(const char *msg_id, uint8_t temp, uint8_t humi, uint8_t led)
{
    char json[256];

    snprintf(json, sizeof(json),
        "{"
        "\"id\":\"%s\","
        "\"code\":200,"
        "\"msg\":\"success\","
        "\"data\":{"
            "\"temp\":{\"value\":%d},"
            "\"shidu\":{\"value\":%d},"
            "\"LED\":{\"value\":%s}"
        "}"
        "}",
        msg_id, temp, humi, led ? "true" : "false");

    MQTT_PublishJson(ONENET_TOPIC_PROPERTY_GET_REPLY, json, 1);
    printf("[OneNET] GetReply: T=%d H=%d LED=%d\r\n", temp, humi, led);
}

/* 心跳保活 */
uint8_t OneNET_Ping(void)
{
    return MQTT_Ping();
}

/* 从 JSON 中提取 msg_id (简单字符串查找) */
static void OneNET_ExtractMsgId(const char *payload, char *id_buf, uint8_t buf_len)
{
    char *p = strstr(payload, "\"id\":\"");
    if (p == NULL)
    {
        id_buf[0] = '\0';
        return;
    }
    p += 6;
    char *end = strchr(p, '\"');
    if (end == NULL || (uint8_t)(end - p) >= buf_len)
    {
        id_buf[0] = '\0';
        return;
    }
    strncpy(id_buf, p, end - p);
    id_buf[end - p] = '\0';
}

/* 处理来自 OneNET 的属性设置指令 (物模型格式)
   payload: {"id":"xxx","version":"1.0","params":{"LED":1}} */
void OneNET_ProcessCommand(char *payload)
{
    if (payload == NULL) return;

    /* 属性获取: params 后为 '[' 数组 */
    if (strstr(payload, "\"params\":[") != NULL)
    {
        char msg_id[32];
        OneNET_ExtractMsgId(payload, msg_id, sizeof(msg_id));

        /* 读取 LED 当前状态: 低电平点亮 = LED ON = true */
        uint8_t led_on = (HAL_GPIO_ReadPin(LED0_GPIO_PORT, LED0_GPIO_PIN) == GPIO_PIN_RESET) ? 1 : 0;

        OneNET_SendPropertyGetReply(msg_id, g_temperature, g_humidity, led_on);
        return;
    }

    char msg_id[32];
    OneNET_ExtractMsgId(payload, msg_id, sizeof(msg_id));

    if (strstr(payload, "\"LED\":true") != NULL ||
        strstr(payload, "\"LED\":1") != NULL)
    {
        LED0(0);
        printf("[OneNET] LED ON\r\n");
        OneNET_SendPropertySetReply(msg_id, 200, "success", 1);
    }
    else if (strstr(payload, "\"LED\":false") != NULL ||
             strstr(payload, "\"LED\":0") != NULL)
    {
        LED0(1);
        printf("[OneNET] LED OFF\r\n");
        OneNET_SendPropertySetReply(msg_id, 200, "success", 0);
    }
    else
    {
        printf("[OneNET] Unknown cmd: %s\r\n", payload);
    }
}

/* 检查是否有收到的属性设置指令 */
uint8_t OneNET_CheckReceive(void)
{
    char payload[128];
    if (MQTT_CheckReceive(payload, sizeof(payload)) == MQTT_OK)
    {
        OneNET_ProcessCommand(payload);
        return ONENET_OK;
    }
    return ONENET_ERROR;
}

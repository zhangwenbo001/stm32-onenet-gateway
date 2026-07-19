#include "mqtt.h"
#include "esp8266.h"
#include "./SYSTEM/delay/delay.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>
#include <stdio.h>

static uint8_t g_mqtt_rx_buf[MQTT_RX_BUF_SIZE];
static uint16_t g_mqtt_rx_len = 0;

/* 变长长度编码 */
static uint16_t MQTT_EncodeRemainingLength(uint16_t length, uint8_t *buf)
{
    uint16_t i = 0;
    do {
        uint8_t byte = length % 128;
        length /= 128;
        if (length > 0) {
            byte |= 0x80;
        }
        buf[i++] = byte;
    } while (length > 0);
    return i;
}

/* 构建 MQTT CONNECT 报文 */
uint8_t MQTT_Connect(const char *client_id, const char *username, const char *password)
{
    uint8_t packet[256];
    uint16_t pos = 0;
    uint16_t client_id_len = strlen(client_id);
    uint16_t username_len = strlen(username);
    uint16_t password_len = strlen(password);
    uint16_t remaining_len;
    uint8_t encode_buf[4];
    uint8_t encode_len;

    /* 固定头 */
    packet[pos++] = MQTT_CONNECT;

    /* 剩余长度 = 可变头(10) + 负载长度 */
    remaining_len = 10 + 2 + client_id_len + 2 + username_len + 2 + password_len;
    encode_len = MQTT_EncodeRemainingLength(remaining_len, encode_buf);
    memcpy(&packet[pos], encode_buf, encode_len);
    pos += encode_len;

    /* 可变头：协议名 "MQTT" */
    packet[pos++] = 0x00;
    packet[pos++] = 0x04;
    packet[pos++] = 'M';
    packet[pos++] = 'Q';
    packet[pos++] = 'T';
    packet[pos++] = 'T';

    /* 协议级别 4 (MQTT 3.1.1) */
    packet[pos++] = 0x04;

    /* 连接标志：用户名+密码+清理会话 */
    packet[pos++] = 0xC2;

    /* 保持连接时间 60 秒 */
    packet[pos++] = 0x00;
    packet[pos++] = 0x3C;

    /* Client ID */
    packet[pos++] = (client_id_len >> 8) & 0xFF;
    packet[pos++] = client_id_len & 0xFF;
    memcpy(&packet[pos], client_id, client_id_len);
    pos += client_id_len;

    /* Username (产品ID) */
    packet[pos++] = (username_len >> 8) & 0xFF;
    packet[pos++] = username_len & 0xFF;
    memcpy(&packet[pos], username, username_len);
    pos += username_len;

    /* Password (设备密钥) */
    packet[pos++] = (password_len >> 8) & 0xFF;
    packet[pos++] = password_len & 0xFF;
    memcpy(&packet[pos], password, password_len);
    pos += password_len;

    /* 发送报文 */
    printf("[MQTT] Sending CONNECT packet, len=%d\r\n", pos);
    printf("[MQTT] HEX:");
    for (uint16_t i = 0; i < pos; i++) printf(" %02X", packet[i]);
    printf("\r\n");
    ESP8266_ClearRxBuf();
    if (ESP8266_TCPSend(packet, pos) != ESP8266_OK)
    {
        printf("[MQTT] TCPSend FAILED\r\n");
        return MQTT_ERROR;
    }
    printf("[MQTT] CONNECT sent, waiting ACK...\r\n");

    /* 等待 CONNACK */
    return MQTT_WaitACK(5000);
}

/* 订阅主题 */
uint8_t MQTT_Subscribe(const char *topic, uint8_t qos)
{
    uint8_t packet[128];
    uint16_t pos = 0;
    uint16_t topic_len = strlen(topic);
    uint16_t remaining_len;
    uint8_t encode_buf[4];
    uint8_t encode_len;
    static uint16_t packet_id = 1;

    /* 固定头 */
    packet[pos++] = MQTT_SUBSCRIBE;

    /* 剩余长度 */
    remaining_len = 2 + 2 + topic_len + 1;
    encode_len = MQTT_EncodeRemainingLength(remaining_len, encode_buf);
    memcpy(&packet[pos], encode_buf, encode_len);
    pos += encode_len;

    /* 报文标识符 */
    packet[pos++] = (packet_id >> 8) & 0xFF;
    packet[pos++] = packet_id & 0xFF;
    packet_id++;

    /* 主题过滤器 */
    packet[pos++] = (topic_len >> 8) & 0xFF;
    packet[pos++] = topic_len & 0xFF;
    memcpy(&packet[pos], topic, topic_len);
    pos += topic_len;

    /* QoS */
    packet[pos++] = qos;

    /* 发送报文 */
    printf("[MQTT] SUBSCRIBE sending, topic=%s, len=%d\r\n", topic, pos);
    ESP8266_ClearRxBuf();
    if (ESP8266_TCPSend(packet, pos) != ESP8266_OK)
    {
        printf("[MQTT] SUBSCRIBE TCPSend FAILED\r\n");
        return MQTT_ERROR;
    }
    printf("[MQTT] SUBSCRIBE sent, waiting ACK...\r\n");

    /* 等待 SUBACK */
    uint8_t ret = MQTT_WaitACK(5000);
    if (ret != MQTT_OK)
    {
        printf("[MQTT] SUBSCRIBE WaitACK returned %d, rx: %s\r\n", ret, ESP8266_GetRxBuf());
    }
    return ret;
}

/* 发布消息 (原始字节) */
uint8_t MQTT_Publish(const char *topic, const uint8_t *payload, uint16_t len, uint8_t qos)
{
    uint8_t packet[512];
    uint16_t pos = 0;
    uint16_t topic_len = strlen(topic);
    uint16_t remaining_len;
    uint8_t encode_buf[4];
    uint8_t encode_len;
    static uint16_t packet_id = 1;

    /* 固定头 */
    packet[pos++] = MQTT_PUBLISH | (qos << 1);

    /* 剩余长度 */
    remaining_len = 2 + topic_len + len;
    if (qos > 0) {
        remaining_len += 2;
    }
    encode_len = MQTT_EncodeRemainingLength(remaining_len, encode_buf);
    memcpy(&packet[pos], encode_buf, encode_len);
    pos += encode_len;

    /* 主题名 */
    packet[pos++] = (topic_len >> 8) & 0xFF;
    packet[pos++] = topic_len & 0xFF;
    memcpy(&packet[pos], topic, topic_len);
    pos += topic_len;

    /* 报文标识符 (QoS > 0 时) */
    if (qos > 0) {
        packet[pos++] = (packet_id >> 8) & 0xFF;
        packet[pos++] = packet_id & 0xFF;
        packet_id++;
    }

    /* 载荷 */
    memcpy(&packet[pos], payload, len);
    pos += len;

    /* 发送报文 */
    return ESP8266_TCPSend(packet, pos) == ESP8266_OK ? MQTT_OK : MQTT_ERROR;
}

/* 发布 JSON (物模型格式，无 TLV 封装) */
uint8_t MQTT_PublishJson(const char *topic, const char *json, uint8_t qos)
{
    uint16_t json_len = strlen(json);
    return MQTT_Publish(topic, (const uint8_t *)json, json_len, qos);
}

/* 心跳请求 */
uint8_t MQTT_Ping(void)
{
    uint8_t packet[2] = {MQTT_PINGREQ, 0x00};
    return ESP8266_TCPSend(packet, 2) == ESP8266_OK ? MQTT_OK : MQTT_ERROR;
}

/* 断开连接 */
uint8_t MQTT_Disconnect(void)
{
    uint8_t packet[2] = {MQTT_DISCONNECT, 0x00};
    return ESP8266_TCPSend(packet, 2) == ESP8266_OK ? MQTT_OK : MQTT_ERROR;
}

/* 扫描 rx 缓冲区内所有 +IPD 数据块，找到第一个 PUBLISH 报文
   返回: payload 指针，通过参数传出 payload_len
   非 PUBLISH 块被跳过，不会阻塞后续块 */
static uint8_t *MQTT_FindPublish(uint16_t *payload_len, uint8_t verbose)
{
    char *buf = ESP8266_GetRxBuf();
    if (buf == NULL) return NULL;

    char *pos = buf;
    *payload_len = 0;
    uint16_t rlen  = strlen(buf);

    if (verbose && rlen > 0) {
        printf("[RXD] buf_len=%d, head=", rlen);
        for (uint16_t i = 0; i < (rlen > 40 ? 40 : rlen); i++) {
            uint8_t c = (uint8_t)buf[i];
            if (c >= 0x20 && c < 0x7F) printf("%c", c);
            else printf("\\x%02X", c);
        }
        printf("\r\n");
    }

    while (1) {
        char *ipd = strstr(pos, "+IPD,");
        if (ipd == NULL) {
            if (verbose && rlen > 0) printf("[RXD] no +IPD found in buf\r\n");
            return NULL;
        }

        char *colon = strchr(ipd, ':');
        if (colon == NULL) {
            if (verbose) printf("[RXD] +IPD found but no ':', buf=%s\r\n", buf);
            return NULL;
        }

        uint8_t *pkt = (uint8_t *)(colon + 1);
        uint8_t first = pkt[0];

        if (verbose) printf("[RXD] +IPD block first_byte=0x%02X\r\n", first);

        if ((first & 0xF0) == MQTT_PUBLISH) {
            uint16_t rem_len = (uint16_t)pkt[1];
            uint8_t *body = &pkt[2];
            uint16_t topic_len = ((uint16_t)body[0] << 8) | body[1];
            uint16_t offset = 2 + topic_len;
            if ((first & 0x06) == 0x02) offset += 2;
            *payload_len = rem_len - offset;
            return body + offset;
        }

        /* 不是 PUBLISH，跳过此 +IPD 块继续往后找 */
        pos = colon + 1;
    }
}

/* 等待 ACK 响应 — 遍历所有 +IPD 块，避免旧 PINGRESP 阻塞 */
uint8_t MQTT_WaitACK(uint32_t timeout_ms)
{
    uint32_t tick_start = xTaskGetTickCount();
    uint32_t timeout_ticks = (timeout_ms + portTICK_PERIOD_MS - 1) / portTICK_PERIOD_MS;

    while (1)
    {
        char *buf = ESP8266_GetRxBuf();
        if (buf != NULL)
        {
            char *pos = buf;
            while (1)
            {
                char *ipd = strstr(pos, "+IPD,");
                if (ipd == NULL) break;
                char *colon = strchr(ipd, ':');
                if (colon == NULL) break;

                uint8_t *pkt = (uint8_t *)(colon + 1);
                uint8_t first_byte = pkt[0];

                /* CONNACK (0x20) */
                if (first_byte == MQTT_CONNACK)
                {
                    uint8_t connack_flags  = pkt[2];
                    uint8_t connack_ret    = pkt[3];
                    printf("[MQTT] CONNACK flags=0x%02X ret=0x%02X\r\n",
                           connack_flags, connack_ret);
                    if (connack_ret == 0x00)
                    {
                        printf("[MQTT] CONNECT ACK OK\r\n");
                        return MQTT_OK;
                    }
                    printf("[MQTT] CONNECT ACK FAILED: ret=0x%02X\r\n", connack_ret);
                    return MQTT_ERROR;
                }

                /* SUBACK (0x90) */
                if (first_byte == MQTT_SUBACK)
                {
                    uint8_t suback_ret = pkt[4]; /* pkt[4]=Return Code: 0x00/0x01=OK, 0x80=FAIL */
                    printf("[MQTT] SUBSCRIBE ACK ret=0x%02X %s\r\n",
                           suback_ret, (suback_ret <= 0x01) ? "OK" : "FAIL");
                    if (suback_ret <= 0x01)
                        return MQTT_OK;
                    else
                        return MQTT_ERROR;
                }

                /* PINGRESP (0xD0) */
                if (first_byte == MQTT_PINGRESP)
                {
                    printf("[MQTT] PING ACK OK\r\n");
                    return MQTT_OK;
                }

                /* 不是目标 ACK，跳过此 +IPD 块继续找 */
                pos = colon + 1;
            }
        }

        if ((xTaskGetTickCount() - tick_start) >= timeout_ticks)
        {
            return MQTT_TIMEOUT;
        }

        vTaskDelay(10);
    }
}

/* 检查是否有收到的 MQTT PUBLISH (用于异步接收属性设置指令)
   payload_buf: 存放解析出的 payload 字符串
   buf_size:    缓冲区大小
   返回: MQTT_OK = 收到 PUBLISH, MQTT_ERROR = 无数据 */
uint8_t MQTT_CheckReceive(char *payload_buf, uint16_t buf_size)
{
    uint16_t payload_len;
    uint8_t *p = MQTT_FindPublish(&payload_len, 0);
    if (p == NULL) {
        /* 没有 PUBLISH 但缓冲区有数据，说明是 AT 命令残留垃圾，清掉 */
        if (strlen(ESP8266_GetRxBuf()) > 0) {
            ESP8266_ClearRxBuf();
        }
        return MQTT_ERROR;
    }

    if (payload_len > 0 && payload_len < buf_size) {
        memcpy(payload_buf, p, payload_len);
        payload_buf[payload_len] = '\0';
    } else {
        payload_buf[0] = '\0';
    }

    printf("[MQTT] Recv PUBLISH, payload: %s\r\n", payload_buf);
    ESP8266_ClearRxBuf();
    return MQTT_OK;
}
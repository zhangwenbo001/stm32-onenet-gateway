#ifndef __MQTT_H
#define __MQTT_H

#include "stm32f1xx.h"
#include <stdint.h>

/* MQTT 控制报文类型 */
#define MQTT_CONNECT     0x10
#define MQTT_CONNACK     0x20
#define MQTT_PUBLISH     0x30
#define MQTT_SUBSCRIBE   0x82
#define MQTT_SUBACK      0x90
#define MQTT_PINGREQ     0xC0
#define MQTT_PINGRESP    0xD0
#define MQTT_DISCONNECT  0xE0

/* 返回值 */
#define MQTT_OK          0
#define MQTT_ERROR       1
#define MQTT_TIMEOUT     2

/* 接收缓冲区大小 */
#define MQTT_RX_BUF_SIZE 512

/* 函数声明 */
uint8_t MQTT_Connect(const char *client_id, const char *username, const char *password);
uint8_t MQTT_Subscribe(const char *topic, uint8_t qos);
uint8_t MQTT_Publish(const char *topic, const uint8_t *payload, uint16_t len, uint8_t qos);
uint8_t MQTT_Ping(void);
uint8_t MQTT_Disconnect(void);
uint8_t MQTT_PublishJson(const char *topic, const char *json, uint8_t qos);

/* 接收处理 */
uint8_t MQTT_WaitACK(uint32_t timeout_ms);
uint8_t MQTT_CheckReceive(char *payload_buf, uint16_t buf_size);

#endif

#ifndef __ONENET_H
#define __ONENET_H

#include "stm32f1xx.h"
#include <stdint.h>

/* OneNET Studio 物模型平台参数 */
#define ONENET_MQTT_SERVER    "mqtts.heclouds.com"
#define ONENET_MQTT_PORT      1883
#define ONENET_PRODUCT_ID     "2LUNk94xuG"
#define ONENET_DEVICE_NAME    "device"

/* 物模型 Topic (编译期字符串拼接) */
#define ONENET_TOPIC_PROPERTY_POST      "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/property/post"
#define ONENET_TOPIC_PROPERTY_SET       "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/property/set"
#define ONENET_TOPIC_PROPERTY_SET_REPLY "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/property/set_reply"
#define ONENET_TOPIC_PROPERTY_GET       "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/property/get"
#define ONENET_TOPIC_PROPERTY_GET_REPLY "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/property/get_reply"

/* 返回值 */
#define ONENET_OK             0
#define ONENET_ERROR          1
#define ONENET_TIMEOUT        2

/* 函数声明 */
uint8_t OneNET_Init(void);
uint8_t OneNET_SendData(uint8_t temperature, uint8_t humidity);
uint8_t OneNET_SendLEDStatus(uint8_t status);
uint8_t OneNET_Ping(void);
uint8_t OneNET_CheckReceive(void);
void    OneNET_ProcessCommand(char *payload);
void    OneNET_SendPropertySetReply(const char *msg_id, uint8_t code, const char *msg, uint8_t led_state);
void    OneNET_SendPropertyGetReply(const char *msg_id, uint8_t temp, uint8_t humi, uint8_t led);

#endif

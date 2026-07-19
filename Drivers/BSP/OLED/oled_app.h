#ifndef __OLED_APP_H
#define __OLED_APP_H

#include "stm32f1xx.h"
#include <stdint.h>

#define OLED_PAGE_COUNT     4

#define OLED_PAGE_MAIN      0
#define OLED_PAGE_NET       1
#define OLED_PAGE_SYS       2
#define OLED_PAGE_SENSOR    3

void OLED_APP_Init(void);
void OLED_APP_NextPage(void);
uint8_t OLED_APP_GetPage(void);
void OLED_APP_Update(void);

void OLED_APP_SetTempHumidity(uint8_t temp, uint8_t humi);
void OLED_APP_SetIP(const char *ip);
void OLED_APP_SetWeather(const char *city, const char *desc, int8_t temp);

void OLED_APP_SetClock(uint8_t h, uint8_t m, uint8_t s);
void OLED_APP_SetWiFiStatus(uint8_t connected);
void OLED_APP_SetOneNETStatus(uint8_t online);
void OLED_APP_SetLEDStatus(uint8_t led0, uint8_t led1);
void OLED_APP_SetUptime(uint32_t seconds);
void OLED_APP_SetFreeHeap(uint32_t bytes);

#endif

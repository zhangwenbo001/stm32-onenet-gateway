#include "oled_app.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include <stdio.h>
#include <string.h>

static uint8_t g_page = 0;

static uint8_t  g_temp = 0, g_humi = 0;
static uint8_t  g_h = 0, g_m = 0, g_s = 0;
static char     g_ip[24] = "0.0.0.0";

static char     g_w_city[16] = "--";
static char     g_w_desc[16] = "--";
static int8_t   g_w_temp   = 0;

static uint8_t  g_wifi_ok   = 0;
static uint8_t  g_onenet_ok = 0;
static uint8_t  g_led0 = 0, g_led1 = 0;
static uint32_t g_uptime    = 0;
static uint32_t g_free_heap = 0;

static void CenterString(uint8_t y, const char *str, const SSD1306_Font_t *font, SSD1306_COLOR color)
{
    uint8_t x = (SSD1306_WIDTH - (uint8_t)strlen(str) * font->width) / 2;
    ssd1306_SetCursor(x, y);
    ssd1306_WriteString((char *)str, *font, color);
}

void OLED_APP_Init(void)
{
    ssd1306_Init();
    ssd1306_Fill(Black);
    ssd1306_UpdateScreen();
}

uint8_t OLED_APP_GetPage(void)
{
    return g_page;
}

void OLED_APP_NextPage(void)
{
    g_page = (g_page + 1) % OLED_PAGE_COUNT;
}

void OLED_APP_SetTempHumidity(uint8_t temp, uint8_t humi)
{
    g_temp = temp;
    g_humi = humi;
}

void OLED_APP_SetIP(const char *ip)
{
    if (ip != NULL)
    {
        strncpy(g_ip, ip, sizeof(g_ip) - 1);
        g_ip[sizeof(g_ip) - 1] = '\0';
    }
}

static const char *WeatherShort(const char *en)
{
    if (en == NULL) return "--";
    if      (strstr(en, "Sunny") || strstr(en, "Clear") || strstr(en, "sunny") || strstr(en, "clear")) return "Sunny";
    else if (strstr(en, "Partly") || strstr(en, "partly")) return "Clouds";
    else if (strstr(en, "Cloudy") || strstr(en, "cloudy") || strstr(en, "Overcast") || strstr(en, "overcast")) return "Cloudy";
    else if (strstr(en, "Fog") || strstr(en, "fog") || strstr(en, "Mist") || strstr(en, "mist")) return "Fog";
    else if (strstr(en, "Rain") || strstr(en, "rain") || strstr(en, "Drizzle") || strstr(en, "drizzle"))
    {
        if (strstr(en, "heavy") || strstr(en, "Heavy")) return "HvyRain";
        if (strstr(en, "moderate") || strstr(en, "Moderate")) return "Rain";
        if (strstr(en, "Shower") || strstr(en, "shower") || strstr(en, "showers")) return "Shower";
        return "LgtRain";
    }
    else if (strstr(en, "Thunder") || strstr(en, "thunder") || strstr(en, "Storm") || strstr(en, "storm")) return "Storm";
    else if (strstr(en, "Snow") || strstr(en, "snow")) return "Snow";
    else if (strstr(en, "Haze") || strstr(en, "haze")) return "Haze";
    else return en;
}

void OLED_APP_SetWeather(const char *city, const char *desc, int8_t temp)
{
    if (city) { strncpy(g_w_city, city, sizeof(g_w_city) - 1); g_w_city[sizeof(g_w_city) - 1] = '\0'; }
    if (desc)
    {
        const char *s = WeatherShort(desc);
        strncpy(g_w_desc, s, sizeof(g_w_desc) - 1);
        g_w_desc[sizeof(g_w_desc) - 1] = '\0';
    }
    g_w_temp = temp;
}

void OLED_APP_SetClock(uint8_t h, uint8_t m, uint8_t s)
{
    g_h = h; g_m = m; g_s = s;
}

void OLED_APP_SetWiFiStatus(uint8_t connected)
{
    g_wifi_ok = connected;
}

void OLED_APP_SetOneNETStatus(uint8_t online)
{
    g_onenet_ok = online;
}

void OLED_APP_SetLEDStatus(uint8_t led0, uint8_t led1)
{
    g_led0 = led0;
    g_led1 = led1;
}

void OLED_APP_SetUptime(uint32_t seconds)
{
    g_uptime = seconds;
}

void OLED_APP_SetFreeHeap(uint32_t bytes)
{
    g_free_heap = bytes;
}

static void OLED_ShowPage_Main(void)
{
    char buf[32];

    ssd1306_Fill(Black);

    CenterString(0, "Smart Home v1.0", &Font_7x10, White);

    snprintf(buf, sizeof(buf), "%02d:%02d:%02d", g_h, g_m, g_s);
    CenterString(20, buf, &Font_11x18, White);

    ssd1306_SetCursor(0, 44);
    ssd1306_WriteString(g_w_city, Font_7x10, White);

    snprintf(buf, sizeof(buf), "%dC", g_w_temp);
    ssd1306_SetCursor(SSD1306_WIDTH - (uint8_t)strlen(buf) * 7, 44);
    ssd1306_WriteString(buf, Font_7x10, White);

    CenterString(54, g_w_desc, &Font_6x8, White);

    ssd1306_UpdateScreen();
}

static void OLED_ShowPage_Net(void)
{
    char buf[32];

    ssd1306_Fill(Black);

    CenterString(0, "Network Status", &Font_7x10, White);

    snprintf(buf, sizeof(buf), "WiFi: %s", g_wifi_ok ? "Connected" : "Disconnected");
    CenterString(16, buf, &Font_7x10, White);

    snprintf(buf, sizeof(buf), "IP: %s", g_ip);
    CenterString(30, buf, &Font_7x10, White);

    snprintf(buf, sizeof(buf), "OneNET: %s", g_onenet_ok ? "Online" : "Offline");
    CenterString(44, buf, &Font_7x10, White);

    ssd1306_UpdateScreen();
}

static void OLED_ShowPage_Sys(void)
{
    char buf[24];
    uint8_t uh, um, us;

    ssd1306_Fill(Black);

    CenterString(0, "System Info", &Font_7x10, White);

    snprintf(buf, sizeof(buf), "LED0: %s", g_led0 ? "ON" : "OFF");
    ssd1306_SetCursor(0, 16);
    ssd1306_WriteString(buf, Font_7x10, White);

    snprintf(buf, sizeof(buf), "LED1: %s", g_led1 ? "ON" : "OFF");
    ssd1306_SetCursor(0, 30);
    ssd1306_WriteString(buf, Font_7x10, White);

    uh = g_uptime / 3600;
    um = (g_uptime % 3600) / 60;
    us = g_uptime % 60;
    snprintf(buf, sizeof(buf), "Up: %02d:%02d:%02d", uh, um, us);
    ssd1306_SetCursor(0, 44);
    ssd1306_WriteString(buf, Font_7x10, White);

    if (g_free_heap >= 1024)
        snprintf(buf, sizeof(buf), "Heap: %dKB", (int)(g_free_heap / 1024));
    else
        snprintf(buf, sizeof(buf), "Heap: %dB", (int)g_free_heap);
    ssd1306_SetCursor(0, 54);
    ssd1306_WriteString(buf, Font_7x10, White);

    ssd1306_UpdateScreen();
}

static void OLED_ShowPage_Sensor(void)
{
    char buf[24];

    ssd1306_Fill(Black);

    CenterString(0, "Sensor Data", &Font_7x10, White);

    snprintf(buf, sizeof(buf), "Temp:  %d C", g_temp);
    CenterString(20, buf, &Font_11x18, White);

    snprintf(buf, sizeof(buf), "Humi:  %d %%", g_humi);
    CenterString(42, buf, &Font_11x18, White);

    ssd1306_UpdateScreen();
}

void OLED_APP_Update(void)
{
    switch (g_page)
    {
    case OLED_PAGE_MAIN:
        OLED_ShowPage_Main();
        break;
    case OLED_PAGE_NET:
        OLED_ShowPage_Net();
        break;
    case OLED_PAGE_SYS:
        OLED_ShowPage_Sys();
        break;
    case OLED_PAGE_SENSOR:
        OLED_ShowPage_Sensor();
        break;
    }
}

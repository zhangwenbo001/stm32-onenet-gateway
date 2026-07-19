/**
 * 移植自 afiskon/stm32-ssd1306 (https://github.com/afiskon/stm32-ssd1306)
 * 底层 I2C 改为 Software I2C (PA5=SCL, PA7=SDA)
 * HAL_Delay 改为 delay_ms (FreeRTOS 友好)
 */

#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "soft_i2c.h"
#include "./SYSTEM/delay/delay.h"

/*----------------------------------------------------------------------------*/
/* 低层 I2C 通信 (替换原版 HAL_I2C_Mem_Write)                                  */
/*----------------------------------------------------------------------------*/

void ssd1306_WriteCommand(uint8_t byte)
{
    Soft_I2C_Start();
    Soft_I2C_SendByte(SSD1306_I2C_ADDR);
    Soft_I2C_WaitAck();
    Soft_I2C_SendByte(0x00);         /* 控制字节: 0x00 = 命令 */
    Soft_I2C_WaitAck();
    Soft_I2C_SendByte(byte);
    Soft_I2C_WaitAck();
    Soft_I2C_Stop();
}

void ssd1306_WriteData(uint8_t* buffer, size_t buff_size)
{
    size_t i;
    Soft_I2C_Start();
    Soft_I2C_SendByte(SSD1306_I2C_ADDR);
    Soft_I2C_WaitAck();
    Soft_I2C_SendByte(0x40);         /* 控制字节: 0x40 = 数据 */
    Soft_I2C_WaitAck();
    for (i = 0; i < buff_size; i++)
    {
        Soft_I2C_SendByte(buffer[i]);
        Soft_I2C_WaitAck();
    }
    Soft_I2C_Stop();
}

/*----------------------------------------------------------------------------*/
/* 显存缓冲区                                                                  */
/*----------------------------------------------------------------------------*/

static uint8_t SSD1306_Buffer[SSD1306_BUFFER_SIZE];

void ssd1306_SetDisplayOn(const uint8_t on);

typedef struct {
    uint16_t CurrentX;
    uint16_t CurrentY;
    uint8_t Initialized;
    uint8_t DisplayOn;
} SSD1306_t;

static SSD1306_t SSD1306;

/*----------------------------------------------------------------------------*/
/* 初始化                                                                     */
/*----------------------------------------------------------------------------*/

void ssd1306_Init(void)
{
    Soft_I2C_Init();
    delay_ms(100);

    ssd1306_SetDisplayOn(0);

    ssd1306_WriteCommand(0x20); ssd1306_WriteCommand(0x00);
    ssd1306_WriteCommand(0xB0);
#ifdef SSD1306_MIRROR_VERT
    ssd1306_WriteCommand(0xC0);
#else
    ssd1306_WriteCommand(0xC8);
#endif
    ssd1306_WriteCommand(0x00);
    ssd1306_WriteCommand(0x10);
    ssd1306_WriteCommand(0x40);

    ssd1306_WriteCommand(0x81); ssd1306_WriteCommand(0xFF);

#ifdef SSD1306_MIRROR_HORIZ
    ssd1306_WriteCommand(0xA0);
#else
    ssd1306_WriteCommand(0xA1);
#endif
#ifdef SSD1306_INVERSE_COLOR
    ssd1306_WriteCommand(0xA7);
#else
    ssd1306_WriteCommand(0xA6);
#endif

    ssd1306_WriteCommand(0xA8);
    ssd1306_WriteCommand(0x3F);

    ssd1306_WriteCommand(0xA4);
    ssd1306_WriteCommand(0xD3); ssd1306_WriteCommand(0x00);
    ssd1306_WriteCommand(0xD5); ssd1306_WriteCommand(0xF0);
    ssd1306_WriteCommand(0xD9); ssd1306_WriteCommand(0x22);
    ssd1306_WriteCommand(0xDA); ssd1306_WriteCommand(0x12);
    ssd1306_WriteCommand(0xDB); ssd1306_WriteCommand(0x20);
    ssd1306_WriteCommand(0x8D); ssd1306_WriteCommand(0x14);

    ssd1306_SetDisplayOn(1);

    ssd1306_Fill(Black);
    ssd1306_UpdateScreen();

    SSD1306.CurrentX = 0;
    SSD1306.CurrentY = 0;
    SSD1306.Initialized = 1;
}

/*----------------------------------------------------------------------------*/
/* 显示控制                                                                   */
/*----------------------------------------------------------------------------*/

void ssd1306_Fill(SSD1306_COLOR color)
{
    memset(SSD1306_Buffer, (color == Black) ? 0x00 : 0xFF, sizeof(SSD1306_Buffer));
}

void ssd1306_UpdateScreen(void)
{
    uint8_t i;
    for (i = 0; i < SSD1306_HEIGHT / 8; i++)
    {
        ssd1306_WriteCommand(0xB0 + i);
        ssd1306_WriteCommand(0x00 + SSD1306_X_OFFSET_LOWER);
        ssd1306_WriteCommand(0x10 + SSD1306_X_OFFSET_UPPER);
        ssd1306_WriteData(&SSD1306_Buffer[SSD1306_WIDTH * i], SSD1306_WIDTH);
    }
}

void ssd1306_SetDisplayOn(const uint8_t on)
{
    uint8_t value = on ? 0xAF : 0xAE;
    ssd1306_WriteCommand(value);
    SSD1306.DisplayOn = on;
}

uint8_t ssd1306_GetDisplayOn(void)
{
    return SSD1306.DisplayOn;
}

void ssd1306_SetContrast(const uint8_t value)
{
    ssd1306_WriteCommand(0x81);
    ssd1306_WriteCommand(value);
}

/*----------------------------------------------------------------------------*/
/* 绘图                                                                       */
/*----------------------------------------------------------------------------*/

void ssd1306_DrawPixel(uint8_t x, uint8_t y, SSD1306_COLOR color)
{
    if (x >= SSD1306_WIDTH || y >= SSD1306_HEIGHT) return;
    if (color == White)
        SSD1306_Buffer[x + (y / 8) * SSD1306_WIDTH] |= 1 << (y % 8);
    else
        SSD1306_Buffer[x + (y / 8) * SSD1306_WIDTH] &= ~(1 << (y % 8));
}

void ssd1306_SetCursor(uint8_t x, uint8_t y)
{
    SSD1306.CurrentX = x;
    SSD1306.CurrentY = y;
}

/*----------------------------------------------------------------------------*/
/* 文字显示                                                                   */
/*----------------------------------------------------------------------------*/

char ssd1306_WriteChar(char ch, SSD1306_Font_t Font, SSD1306_COLOR color)
{
    uint32_t i, b, j;

    if (ch < 32 || ch > 126) return 0;

    const uint8_t char_width = Font.char_width ? Font.char_width[ch - 32] : Font.width;

    if (SSD1306_WIDTH < (SSD1306.CurrentX + char_width) ||
        SSD1306_HEIGHT < (SSD1306.CurrentY + Font.height))
        return 0;

    for (i = 0; i < Font.height; i++)
    {
        b = Font.data[(ch - 32) * Font.height + i];
        for (j = 0; j < char_width; j++)
        {
            if ((b << j) & 0x8000)
                ssd1306_DrawPixel(SSD1306.CurrentX + j, SSD1306.CurrentY + i, color);
            else
                ssd1306_DrawPixel(SSD1306.CurrentX + j, SSD1306.CurrentY + i, (SSD1306_COLOR)!color);
        }
    }

    SSD1306.CurrentX += char_width;
    return ch;
}

char ssd1306_WriteString(char* str, SSD1306_Font_t Font, SSD1306_COLOR color)
{
    while (*str)
    {
        if (ssd1306_WriteChar(*str, Font, color) != *str) return *str;
        str++;
    }
    return *str;
}

/*----------------------------------------------------------------------------*/
/* 位图                                                                       */
/*----------------------------------------------------------------------------*/

void ssd1306_DrawBitmap(uint8_t x, uint8_t y, const unsigned char* bitmap, uint8_t w, uint8_t h, SSD1306_COLOR color)
{
    int16_t byteWidth = (w + 7) / 8;
    uint8_t byte;
    uint8_t j, i;

    if (x >= SSD1306_WIDTH || y >= SSD1306_HEIGHT) return;

    for (j = 0; j < h; j++, y++)
    {
        for (i = 0; i < w; i++)
        {
            if (i & 7)
                byte <<= 1;
            else
                byte = (*(const unsigned char *)(&bitmap[j * byteWidth + i / 8]));
            if (byte & 0x80)
                ssd1306_DrawPixel(x + i, y, color);
        }
    }
}

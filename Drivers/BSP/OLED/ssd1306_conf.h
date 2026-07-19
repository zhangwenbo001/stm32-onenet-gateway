/**
 * SSD1306 OLED 配置文件 (移植自 afiskon/stm32-ssd1306)
 * 针对精英V2 STM32F103ZET6 + 软件 I2C 定制
 */

#ifndef __SSD1306_CONF_H__
#define __SSD1306_CONF_H__

#define STM32F1

#define SSD1306_USE_I2C

#define SSD1306_I2C_PORT        hi2c1
#define SSD1306_I2C_ADDR        (0x3C << 1)

#define SSD1306_INCLUDE_FONT_6x8
#define SSD1306_INCLUDE_FONT_7x10
#define SSD1306_INCLUDE_FONT_11x18

#define SSD1306_X_OFFSET  2

#endif /* __SSD1306_CONF_H__ */

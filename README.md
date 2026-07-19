# OneNET_Gateway

基于 STM32 + ESP8266 + FreeRTOS 的智能家居温湿度监控系统，通过 MQTT 协议对接中国移动 OneNET 物联网平台。

## 功能特性

- **温湿度采集**：DHT11 传感器实时采集环境数据
- **云端上报**：MQTT 协议将数据上传至 OneNET 平台，支持物模型
- **远程控制**：手机 APP（OneNET Studio）远程控制板载 LED 开关
- **本地显示**：0.96 寸 OLED 显示温湿度、网络状态、系统信息
- **多任务调度**：FreeRTOS 实现传感器、显示、通信、按键等任务并行

## 硬件平台

| 组件 | 型号 | 说明 |
|------|------|------|
| MCU | STM32F103ZET6 | 正点原子精英V2，72MHz Cortex-M3 |
| WiFi | ESP8266 | NodeMCU，AT 指令模式 |
| 传感器 | DHT11 | 温湿度采集，接 PG11 |
| 显示 | SSD1306 OLED | 0.96寸，软件 I2C（PA5/PA7） |
| LED | 板载 LED0/LED1 | PB5/PE5，低电平点亮 |

## 接线说明

```
STM32精英V2              ESP8266
──────────              ────────
PA2 (TX)  ──────────→  RX
PA3 (RX)  ←──────────  TX
GND       ──────────→  GND
5V        ──────────→  VCC
```

> 注意：P5 接口的 PA2/PA3 跳线帽必须拔掉

## 软件架构

```
OneNET_Gateway/
├── Drivers/
│   ├── BSP/
│   │   ├── ESP8266/      # WiFi 模块驱动
│   │   ├── MQTT/         # MQTT 协议实现
│   │   ├── ONENET/       # OneNET 平台对接
│   │   ├── DHT11/        # 温湿度传感器
│   │   ├── OLED/         # SSD1306 显示驱动
│   │   └── ...
│   └── STM32F1xx_HAL_Driver/
├── Middlewares/
│   └── FreeRTOS/         # RTOS 内核
├── User/
│   ├── main.c            # 主程序入口
│   └── freertos_demo.c   # FreeRTOS 任务创建
└── Projects/MDK-ARM/
    └── OneNET_Gateway.uvprojx  # Keil 工程文件
```

## FreeRTOS 任务

| 任务 | 优先级 | 周期 | 功能 |
|------|--------|------|------|
| sensor_task | 4 | 1s | DHT11 温湿度采集 |
| led_task | 3 | 100ms | 按键扫描与 LED 状态更新 |
| comm_task | 2 | 200ms | 系统状态监控与串口日志 |
| error_task | 1 | 500ms | 传感器故障监控 |
| oled_disp_task | 3 | 200ms | OLED 页面刷新 |
| net_task | 1 | 200ms | WiFi、NTP、天气与 OneNET 通信 |

## 快速开始

1. 将 `User/app_secrets.example.h` 复制为 `User/app_secrets.h`
2. 在 `User/app_secrets.h` 中填写 WiFi 和 OneNET Token（该文件已被 Git 忽略）
3. 用 Keil MDK 打开 `Projects/MDK-ARM/OneNET_Gateway.uvprojx`
4. 编译并下载到开发板
5. 打开串口助手（115200 波特率）查看调试信息
6. 在 OneNET 平台查看设备状态和数据

## 项目亮点

- 实现轻量 MQTT 3.1.1 客户端，支持 CONNECT/SUBSCRIBE/PUBLISH/PINGREQ
- 基于 AT 指令驱动 ESP8266，完成 WiFi 连接和 TCP 通信
- FreeRTOS 多任务设计，按采集、显示、网络和故障监控拆分职责
- OLED 多页面显示，按键切换，支持传感器数据和系统状态展示

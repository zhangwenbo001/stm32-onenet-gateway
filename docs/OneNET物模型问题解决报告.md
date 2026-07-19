# OneNET Studio 物模型对接 — 完整问题解决报告

## 基本信息

| 项目 | 内容 |
|------|------|
| 项目 | STM32F103ZET6 + ESP8266 → OneNET Studio 物模型 |
| 严重程度 | P0 阻塞 → 全部解决 |
| 跨度日期 | 2026-06-16 ~ 2026-06-21 |
| 涉及文件 | `freertos_demo.c`, `freertos_demo.h`, `onenet.h`, `onenet.c`, `mqtt.c`, `mqtt.h`, `esp8266.c`, `esp8266.h`, `oled_app.c`, `oled_app.h`, `usart2.h`, `usart2.c`, `usart.c`, `stm32f1xx_it.c` |
| 问题总数 | 16 |

---

## 问题总览

共遇到 **15 个问题**，按解决顺序排列：

| # | 问题 | 现象 | 根因 | 状态 |
|---|------|------|------|------|
| 1 | MQTT 连接 0x04 | CONNACK ret=0x04 认证失败 | 端口用错 `6002` → `1883` | ✅ |
| 2 | 数据格式不兼容 | 上报成功但平台无数据 | `$dp` + TLV 老格式 → 物模型 `$sys/` | ✅ |
| 3 | 属性标识符不匹配 | 平台属性显示空 | `temperature/humidity` → `temp/shidu` | ✅ |
| 4 | 属性值缺少包裹 | 修复后仍无数据 | 值需 `{"value":...}` 包裹 | ✅ |
| 5 | LED 初始状态未上报 | LED 属性显示 undefined | 未在连接后上报初始状态 | ✅ |
| 6 | bool 类型格式错误 | LED 显示 undefined | `0`/`1` → `true`/`false` | ✅ |
| 7 | PINGRESP 堵塞 PUBLISH | 网页下发 LED 设备无反应 | 旧 PINGRESP 占缓冲区首 `:` 位置 | ✅ |
| 8 | AT 残留垃圾永久脏污 | PUBLISH 无法到达解析层 | SendData 后 AT 回显不清，无 +IPD 不触发清理 | ✅ |
| 9 | 属性获取 dev not subscribed | 网页「获取属性」报 10414 | 只订阅了 set 主题，未订阅 get 主题 | ✅ |
| 10 | 连续下发响应超时 | 快速点击 LED 超时 | 控制一次发 2 个 PUBLISH + 1s 轮询 | ✅ |
| 11 | 断线不重连 | WiFi/MQTT 断开后设备永失联 | 初始化失败 `vTaskDelete(NULL)` 自杀 | ✅ |
| 12 | 天气定时刷新致断连 | 每 30 分钟 HTTP 断 TCP 离线 ~10s | 天气刷新需 TCPClose，高频断连影响 OneNET 在线率 | ✅ |
| 13 | HTTP GET 非透传收不到数据 | `+IPD` 等待反复超时 | 非透传 `CIPSEND=N` 对 HTTP 文本响应不兼容 | ✅ |
| 14 | 透传退出不干净阻塞 MQTT | `CIPSEND=159` 返回 IPMODE=1 ERROR | `+++` 退出 + `CIPMODE=0` 流程在天气失败后未执行 | ✅ |
| 15 | wttr.in 天气解析陷阱 | 描述截断导致温度读 0 | 描述超 16B 截断后指针卡在截断处未跳到 `+数字` | ✅ |
| 16 | DMA+IDLE 优化后系统假死 | OLED 不显示、按键失效、天气/时间丢失 | `DMA1_Channel6_IRQHandler` 未定义，弱定义死循环 | ✅ |

---

## 问题 1：MQTT CONNECT 认证失败 (ret=0x04)

### 现象

```
[MQTT] CONNACK flags=0x00 ret=0x04
[MQTT] CONNECT ACK FAILED: ret=0x04
```

MQTT.fx (PC 端) 用同样参数能连上，STM32+ESP8266 始终失败。

### 排查

| 排查项 | 方法 | 结果 |
|--------|------|------|
| Token 生成算法 | Python 端比对 HMAC-MD5 签名字符串 | ✅ 一致 |
| MQTT CONNECT 报文 | HEX dump 逐字节解码 | ✅ 结构正确 |
| 运营商 DPI 篡改 | PC 切到同一手机热点，MQTT.fx 仍成功 | ✅ 排除 |
| 服务器地址 | 对比代码 vs 官方文档 | ❌ **不一致** |

### 根因

代码中两处定义了服务器参数，实际运行时硬编码覆盖了宏定义：

```c
// onenet.h (宏定义，正确)
#define ONENET_MQTT_SERVER  "mqtts.heclouds.com"
#define ONENET_MQTT_PORT    1883

// freertos_demo.c (运行时实际使用，错误)
ESP8266_TCPConnect("183.230.40.96", 6002);
```

`183.230.40.96:6002` 是 OneNET 老版"多协议接入"端口，设备在 OneNET Studio（新版）创建，认证逻辑不同导致 0x04。

### 修复

```c
// 修改前
ESP8266_TCPConnect("183.230.40.96", 6002)

// 修改后
ESP8266_TCPConnect(ONENET_MQTT_SERVER, ONENET_MQTT_PORT)
```

---

## 问题 2：数据上报格式不兼容物模型

### 现象

MQTT 连接成功后，串口显示 `SEND OK`，但 OneNET 平台属性页无任何数据。

### 根因

代码使用老版 `$dp` + TLV 格式：

```
Topic:  $dp
格式:   TLV(Type=0x03) + {"datastreams":[{"id":"temperature","datapoints":[{"value":25}]}]}
```

OneNET Studio 要求物模型格式：

```
Topic:  $sys/{pid}/{device}/thing/property/post
格式:   纯 JSON {"id":"1","version":"1.0","params":{...}}
```

### 修复

**onenet.h** — 新增 3 个物模型 Topic 宏：

```c
#define ONENET_TOPIC_PROPERTY_POST      "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/property/post"
#define ONENET_TOPIC_PROPERTY_SET       "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/property/set"
#define ONENET_TOPIC_PROPERTY_SET_REPLY "$sys/" ONENET_PRODUCT_ID "/" ONENET_DEVICE_NAME "/thing/property/set_reply"
```

**onenet.c** — 数据格式改为物模型 JSON，去掉 TLV 封装：

```json
// 新版格式
{"id":"1","version":"1.0","params":{"temp":{"value":25},"shidu":{"value":65}}}
```

**mqtt.c** — 新增 `MQTT_PublishJson`（纯 JSON 发送）和 `MQTT_CheckReceive`（PUBLISH 接收解析），删除旧的 `MQTT_PublishData`（TLV 封装）。

---

## 问题 3：属性标识符与物模型定义不匹配

### 现象

修复 Topic 和格式后，上报 JSON `{"id":"1","version":"1.0","params":{"temperature":...}}` 发送成功，但平台属性页无数据。

### 根因

代码中的 JSON key 名与物模型定义的**标识符**不一致：

| 属性 | 代码中 key | 物模型标识符 | 匹配？ |
|------|-----------|-------------|--------|
| 温度 | `"temperature"` | `"temp"` | ❌ |
| 湿度 | `"humidity"` | `"shidu"` | ❌ |
| 数据类型 | `float` → `%.1f` | `int32` | ❌ |

### 修复

将 JSON key 和数据类型改为与物模型定义严格一致：

```c
// 修改前
uint8_t OneNET_SendData(float temperature, float humidity);
// "...\"temperature\":{\"value\":%.1f}, \"humidity\":{\"value\":%.1f}..."

// 修改后
uint8_t OneNET_SendData(uint8_t temperature, uint8_t humidity);
// "...\"temp\":{\"value\":%d}, \"shidu\":{\"value\":%d}..."
```

---

## 问题 4：属性值缺少 `{"value":...}` 包裹

### 现象

修正标识符后仍无数据。

### 根因

误以为物模型上报时属性值直接写数字即可：

```json
// 错误（直接值）
{"params":{"temp":25,"shidu":65}}

// 正确（需要 value 包裹）
{"params":{"temp":{"value":25},"shidu":{"value":65}}}
```

OneNET Studio 物模型要求每个属性值用 `{"value": xxx}` 包裹（属性设置下发时平台也用此格式）。

### 修复

```c
// 修改前
"\"temp\":%d," → "temp":25
"\"shidu\":%d" → "shidu":65

// 修改后
"\"temp\":{\"value\":%d}," → "temp":{"value":25}
"\"shidu\":{\"value\":%d}" → "shidu":{"value":65}
```

---

## 问题 5：LED 初始状态未上报

### 现象

OneNET 上线后属性页 `LED` 显示 **undefined**，因平台从未收到过 LED 的值。

### 根因

代码只在收到属性设置指令时才调 `OneNET_SendLEDStatus()`，从未在连接成功后主动上报初始状态。

### 修复

在 `freertos_demo.c` 的 `net_task` 中，`OneNET_Init()` 返回成功之后加入：

```c
printf("[NET] OneNET Online!\r\n");

/* 上报 LED 初始状态 */
OneNET_SendLEDStatus(0);  // ← 新增

/* 主循环... */
```

---

## 问题 6：bool 类型格式错误 — 上报 0/1 而非 true/false

### 现象

LED 初始状态上报后，属性页仍显示 undefined。

### 根因

物模型中 LED 定义为 `bool` 类型，JSON 中必须用 `true`/`false`，而非数字 `0`/`1`：

```json
// 错误
{"params":{"LED":{"value":0}}}
{"params":{"LED":{"value":1}}}

// 正确
{"params":{"LED":{"value":false}}}
{"params":{"LED":{"value":true}}}
```

### 修复

```c
// 修改前
snprintf(json, sizeof(json), "...\"value\":%d...", msg_id, status);

// 修改后
snprintf(json, sizeof(json), "...\"value\":%s...", msg_id, status ? "true" : "false");
```

---

## 问题 7：PINGRESP 堵塞 PUBLISH — 网页下发 LED 设备无反应

### 现象

平台属性设置下发后，设备端串口无任何 `[MQTT] Recv PUBLISH` 输出，LED 不响应。但设备在线、温湿度上报正常。

### 排查

添加诊断代码 `MQTT_FindPublish(verbose=1)`，每秒打印接收缓冲区内容：

```
[RXD] buf_len=59, head=AT+CIPSEND=2\x0D\x0A...\x0D\x0A\xD0\x00
[RXD] +IPD block first_byte=0xD0
[RXD] no +IPD found in buf
```

缓冲区中有 ESP8266 PINGREQ 的 `+IPD,0,2:\xD0\x00`（PINGRESP），每次 `strchr(buf, ':')` 都匹配到它，首字节 `0xD0` ≠ `0x30`(PUBLISH) → 返回 ERROR，但**不清缓冲区**。真正的下发 PUBLISH 报文即使到达，也被旧数据挡在后面永远读不到。

### 根因

`MQTT_FindPacketStart` 用 `strchr(rx_buf, ':')` 只取第一个 `:` 后的数据。PINGRESP 每 30 秒一条（首字节 0xD0），如果连续跑几分钟，缓冲区堆积多条 +IPD 块，`MQTT_CheckReceive` 只检查第一个块就返回 ERROR。

### 修复

删除 `MQTT_FindPacketStart`，新增 `MQTT_FindPublish` — 从缓冲区头部开始**逐个遍历所有 `+IPD` 块**，跳过非 PUBLISH 块（0xD0 PINGRESP 等），找到 PUBLISH 才返回，否则继续往后找。同时 `MQTT_WaitACK` 也改为逐块扫描。

```c
// 核心逻辑
while (1) {
    char *ipd = strstr(pos, "+IPD,");
    char *colon = strchr(ipd, ':');
    uint8_t *pkt = (uint8_t *)(colon + 1);
    uint8_t first = pkt[0];

    if ((first & 0xF0) == MQTT_PUBLISH) {
        // 找到！解析 payload 返回
        return body + offset;
    }
    // 不是 PUBLISH，从 colon 之后继续找下一个 +IPD
    pos = colon + 1;
}
```

---

## 问题 8：AT 残留垃圾永久脏污 + 先发后收时序

### 现象

修复 PINGRESP 堵塞后，仍然收不到 PUBLISH。诊断输出显示：

```
[RXD] buf_len=64, head=AT+CIPSEND=126\x0D\x0A\x0D\x0AOK\x0D\x0A> \x0D\x0ARecv 126 bytes
[RXD] +IPD block first_byte=0x40
[RXD] no +IPD found in buf
```

缓冲区永久被 `AT+CIPSEND=126\r\n\r\nOK\r\n> \r\nRecv 126 bytes\r\nSEND OK\r\n` 占满。

### 根因（双重）

**A. net_task 先发后收**：
```
循环: tick++ → SendData (每 10s) → Ping → CheckReceive → delay(1s)
```
`ESP8266_TCPSend` → `ESP8266_SendCmd` → `ESP8266_ClearRxBuf()` 每次清空缓冲区。下发 PUBLISH 如果在两次 `CheckReceive` 之间到达，会被下一次 `SendData` 的 `ClearRxBuf` 直接清掉。

**B. AT 残留不清理**：
`MQTT_CheckReceive` 只在找到 PUBLISH 时才调 `ESP8266_ClearRxBuf()`。缓冲区满 64 字节 AT 垃圾且不含真正的 `+IPD` 数据时，`MQTT_FindPublish` 返回 NULL，`CheckReceive` 返回 ERROR，**不清理**。缓冲区永久脏污形成死锁。

### 修复

**修复 A** — 调整 net_task 循环顺序为「先收后发」：

```c
while (1) {
    OneNET_CheckReceive();  // 先收指令
    tick++;
    if (tick % 10 == 0) OneNET_SendData(...);  // 再发数据
    ...
    vTaskDelay(1000);
}
```

**修复 B** — `MQTT_CheckReceive` 在找不到 PUBLISH 但缓冲区有数据时自动清理：

```c
if (p == NULL) {
    if (strlen(ESP8266_GetRxBuf()) > 0) ESP8266_ClearRxBuf();
    return MQTT_ERROR;
}
```

---

## 问题 9：属性获取功能缺失

### 现象

在 OneNET 网页端「设备调试 → 属性获取」操作时，调试日志显示：

```json
{"code":10414, "msg":"获取属性失败:dev not subscribed"}
```

### 根因

代码只订阅了 `thing/property/set`（属性设置），未订阅 `thing/property/get`（属性获取）和 `thing/property/get_reply`（获取回复）。平台下发 get 指令后设备无订阅 → 无响应 → 报 10414。

### 修复

1. `onenet.h` 新增 Topic 宏 `ONENET_TOPIC_PROPERTY_GET` / `ONENET_TOPIC_PROPERTY_GET_REPLY`
2. `OneNET_Init` 增加订阅 `thing/property/get`
3. 新增 `OneNET_SendPropertyGetReply` — 收到 get 后回复 temp/shidu/LED 当前值
4. `OneNET_ProcessCommand` 新增分支：`"params":["`（获取请求）→ 调 `SendPropertyGetReply`

---

## 问题 10：连续快速下发响应超时

### 现象

平台快速点击 LED 开关（间隔 < 2 秒），设备响应超时。

### 根因（双重）

**A. 重复 PUBLISH**：每次 LED 控制执行 `OneNET_SendLEDStatus`（post 上报）+ `OneNET_SendPropertySetReply`（set_reply），共**两次** CIPSEND 交互，耗时约 1s。

**B. 轮询间隔过长**：`CheckReceive` 每秒只检查一次，指令到达后最多等 1 秒才开始处理。

### 修复

**修复 A** — 合并回复：`set_reply` JSON 中直接包含 LED 当前值，删除单独的 `SendLEDStatus` 调用。

```json
// 修改后，一次 PUBLISH 同时完成回复+状态上报
{"id":"xxx","code":200,"msg":"success","data":{"LED":{"value":true}}}
```

**修复 B** — 加快轮询：`vTaskDelay(1000)` → `vTaskDelay(200)`，tick 阈值同步放大 5 倍（10→50, 30→150）。

| 指标 | 优化前 | 优化后 |
|------|--------|--------|
| 单次 LED 控制 PUBLISH 数 | 2 | 1 |
| 响应延迟 | ~1s | ~200ms |

---

## 问题 11：断线不重连 — WiFi/MQTT 断开后设备永久失联

### 现象

WiFi 路由器重启或 OneNET 服务器临时不可达等常见场景下，设备离线后不再上线，只能断电重启。

### 根因

`net_task` 初始化阶段有 4 处失败直接自杀：

```c
// freertos_demo.c net_task 中 4 处（行 300 / 311 / 372 / 381）
if (ESP8266_Init() != ESP8266_OK)    { vTaskDelete(NULL); return; }  // 1
if (WiFi_Connect(...) != OK)         { vTaskDelete(NULL); return; }  // 2
if (TCP_Connect(...) != OK)          { vTaskDelete(NULL); return; }  // 3
if (OneNET_Init() != OK)             { vTaskDelete(NULL); return; }  // 4
```

`vTaskDelete(NULL)` 直接销毁 `net_task` 自身，整个 FreeRTOS 任务消失。其他任务（sensor/led/oled）继续运行但永远无法通信。

### 修复

4 处 `vTaskDelete(NULL)` 全部替换为 `goto retry` + 延时 10 秒重试：

```c
retry_esp8266:      // ESP8266/WiFi 级重试入口
    if (ESP8266_Init() != OK)  { ... delay(10s); goto retry_esp8266; }
    if (WiFi_Connect() != OK)  { ... delay(10s); goto retry_esp8266; }

retry_onenet:       // TCP/MQTT 级重试入口
    if (TCP_Connect() != OK)   { ... delay(10s); goto retry_onenet; }
    if (OneNET_Init() != OK)   { TCPClose(); delay(10s); goto retry_onenet; }
```

**设计考量**：
- `retry_esp8266` 和 `retry_onenet` 两个标签分离 — WiFi 级故障只重试 WiFi，TCP 级故障不回头重置 ESP8266
- 间隔 10 秒避免短时间高频重连耗尽服务器资源

---

## 问题 12：天气定时刷新导致设备频繁离线

### 现象

OLED 天气页需定时更新，但 HTTP 获取天气（wttr.in API）必须先断开 OneNET TCP 连接（ESP8266 单 TCP 通道），导致每 30 分钟设备离线 5~10 秒。

### 根因

原实现每 30 分钟在主循环中无条件执行：`TCPClose → HTTP GET → TCPConnect → OneNET_Init`。此流程有两个问题：

1. **频率过高**：天气以小时为单位变化，30 分钟刷新无必要
2. **重连无保护**：`TCPConnect` 或 `OneNET_Init` 失败仅打印日志，之后设备永久离线

### 修复（双重）

**修复 A — 按键触发替代定时**：删除主循环定时刷新代码，改为 WK_UP 按键触发。用户想看天气时主动按一下，按需刷新。

```c
// led_task 中
if (key == WKUP_PRES) {
    g_weather_refresh = 1;      // 设置标志
}

// net_task 主循环中
if (g_weather_refresh) {
    g_weather_refresh = 0;
    TCPClose → HTTP → TCPConnect → OneNET_Init
}
```

**修复 B — 刷新后重连加入重试**：天气获取后的 `TCPConnect` / `OneNET_Init` 失败时不再悄悄掉线，改为 `goto retry_onenet` 确保必定恢复连接。

```
刷新流程: TCPClose → HTTP GET 天气 → TCPConnect → OneNET_Init → 补发LED状态
                      失败: 只影响天气显示，不影响重连       失败: goto retry_onenet
```

**按键分配**：

| 按键 | 引脚 | 功能 |
|------|------|------|
| KEY0 | PE4 | OLED 页面切换 |
| KEY1 | PE3 | LED1 翻转 |
| WK_UP | PA0 | 天气刷新 |

---

## 最终验证

### 串口日志

```
[NET] TCP Connected
[MQTT] CONNACK flags=0x00 ret=0x00          ✅
[OneNET] Subscribed: .../thing/property/set ✅
[OneNET] Subscribed: .../thing/property/get ✅
[NET] OneNET Online!
/* LED 初始状态上报 SEND OK */              ✅
[NET] Data uploaded: T=24C H=65%            ✅ 每10s
[MQTT] Recv PUBLISH, payload: {..."LED":1...}
[OneNET] LED ON                             ✅
```

### 平台验证

| 功能 | 预期 | 实际 |
|------|------|------|
| 温湿度上报 | T=24 H=65 | ✅ |
| LED 远程开关 | 网页下发→LED 响应 | ✅ |
| 属性获取 | 返回当前 temp/shidu/LED | ✅ |
| 连续快速控制 | 无超时 | ✅ |
| 断线自动重连 | WiFi/OneNET 断开后自动恢复 | ✅ |
| WK_UP 天气刷新 | 按键触发→HTTP 获取→重连 | ✅ |

---

## 问题 16：USART2 DMA+IDLE 优化后系统假死

### 背景

将 USART2（ESP8266 通信通道）从单字节中断模式升级为 DMA+IDLE 模式，以将中断频率从 ~11520次/秒 降至 ~100次/秒。涉及修改 4 个文件：

| 文件 | 改动 |
|------|------|
| `Drivers/BSP/USART2/usart2.h` | 新增 DMA 缓冲宏、`hdma_usart2_rx` 句柄、`USART2_ConsumeDmaRx()` 等声明 |
| `Drivers/BSP/USART2/usart2.c` | 重写为 DMA 循环接收 512B + UART IDLE 帧检测 + 半满/全满消费 |
| `Drivers/SYSTEM/usart/usart.c` | MspInit 追加 `DMA1_Channel6` 初始化；RxCpltCallback USART2 分支改为直接消费 |
| `Drivers/BSP/ESP8266/esp8266.c` | 零改动（接口兼容） |

### 现象

编译通过、烧录后小数据量 AT 指令通信正常（"OK"、"CONNECT" 等 <256B 响应均成功），但以下功能全部失效：

- **OLED 不显示**时间、天气数据
- **按键翻页失效**
- 串口输出停留在 WiFi Connected / IP 获取后即无新输出

串口日志截至：
```
[NET] WiFi Connected
[NET] IP: 10.91.40.76
（之后无任何输出，系统假死）
```

### 排查

| 排查项 | 方法 | 结果 |
|--------|------|------|
| 编译错误 | ARM Compiler 5 完整编译链接 | 0 Error 0 Warning |
| 小数据量通信 | AT 指令响应 <256B | ✅ 正常（IDLE 中断消费） |
| 大数据量通信 | 天气 HTTP 响应、MQTT 报文 >256B | ❌ 系统假死 |
| 中断向量表 | 检查启动文件 `DMA1_Channel6_IRQHandler` 定义 | ❌ **仅有弱定义 `B .`** |

### 根因

**`DMA1_Channel6_IRQHandler` 未在 `stm32f1xx_it.c` 中实现**。

USART2 DMA+IDLE 架构依赖两种中断消费数据：

```
小数据量 (<256B)：数据到达 → 总线空闲 → UART IDLE 中断 → USART2_IRQHandler 消费 ✅
大数据量 (>256B)：收满 256B → DMA HT 中断 → DMA1_Channel6_IRQn → ??? → 死循环 ❌
```

AT 指令响应多数为几个字节，IDLE 中断即可覆盖（这也是为什么前几步看起来正常）。但获取天气（HTTP 响应 ~500B）和 MQTT 连接报文时，一旦收满 256 字节触发 DMA 半满中断，CPU 跳转到启动文件中 `DMA1_Channel6_IRQHandler` 的**弱定义默认实现**——`B .`（原地跳转死循环），系统彻底挂死。

```
startup_stm32f103xe.s:278:
  DMA1_Channel6_IRQHandler
      EXPORT  DMA1_Channel6_IRQHandler   [WEAK]
      B   .                              ← 这里，永远的原地跳转
```

### 修复

在 `User/stm32f1xx_it.c` 中新增两处：

**1. 引入头文件**（访问 `hdma_usart2_rx`）：
```c
#include "usart2.h"
```

**2. 新增 ISR 实现**：
```c
void DMA1_Channel6_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx);
}
```

HAL 库内部会根据 DMA 事件类型自动调用 `HAL_UART_RxHalfCpltCallback`（HT）或 `HAL_UART_RxCpltCallback`（TC），这两个回调在 `usart2.c` 中均已实现为调用 `USART2_ConsumeDmaRx()` 消费数据。

### 验证

修复后重新烧录，所有功能恢复正常：

```
[PDD] GetTime OK: 23:50:41                    ← NTP 时间获取成功
[WEA] Zhengzhou Light Rain 18C                ← 天气获取成功
[NET] OneNET Online!                          ← MQTT 连接+上报成功
[NET] Data uploaded: T=24C H=63%              ← 温湿度上报正常
[LED] KEY0 -> OLED page 1/2/3/0               ← 按键翻页正常
```

---

## 经验教训（续）

16. **新增外设中断必须注册 ISR** — DMA 通道、TIM、EXTI 等 HAL 配置中 `HAL_NVIC_EnableIRQ` 仅仅是使能 NVIC，不负责提供 ISR 函数体。启动文件中的弱定义默认实现是 `B .`（死循环），一旦中断触发系统直接挂死。任何新增中断号都必须检查对应的 `xxx_IRQHandler` 是否已有覆盖实现。

17. **DMA+IDLE 架构存在中断分类** — IDLE 中断仅在小数据包或帧结束时触发，DMA 半满/全满中断是持续大流量时的唯一消费路径。只验证小数据量 AT 指令不足以覆盖所有场景，必须用大报文（HTTP/MQTT）进行完整路径测试。



7. **ESP8266 接收缓冲区不可靠假设顺序** — 多条 +IPD 块并存时，不能假定第一个块就是目标报文。必须遍历所有块。

8. **AT 命令响应的接收缓冲区必须主动清理** — ESP8266 每次 CIPSEND 后的 `> ` 和 `Recv XX bytes` 回显会堆积。仅靠 `ClearRxBuf` 在 SendCmd 前的清理不够，接收侧也需要垃圾回收机制。

9. **发送操作销毁未处理数据** — `ClearRxBuf` 是双刃剑：清掉脏数据的同时也可能清掉刚刚到达的 PUBLISH。发送前必须先消费缓冲区中的有效数据。

10. **MQTT 主题订阅完整性** — set/get/post 是物模型三件套，只订 set 不订 get 会导致平台查询失败。

11. **FreeRTOS 任务不应自杀** — `vTaskDelete(NULL)` 在初始化失败时直接杀死通信任务，导致后续永远无法恢复。应改为 goto 循环重试，设备才能自适应网络波动。

12. **HTTP 与 MQTT 共享单 TCP 通道的代价** — ESP8266 AT 固件只支持一个 TCP 连接，HTTP 获取天气必须先断开 MQTT。定时高频刷新破坏连接稳定性，按键按需触发是更合理的方案。

13. **非透传模式收不到 HTTP 响应** — 原 `ESP8266_HTTPGet` 用 `AT+CIPSEND=N` + `WaitResponse("+IPD")`，但 +IPD 头后紧跟的二进制 MQTT 解析逻辑对 HTTP 文本响应无效，数据被标记为"残留垃圾"自动清理。改为透传模式 (`CIPMODE=1` → `CIPSEND`(> 模式) → 直接发数据 → 收裸响应) 后正常。

14. **透传退出不干净阻塞 MQTT** — 透传 `+++` 退出 + `CIPCLOSE` + `CIPMODE=0` 流程如果某个环节失败，ESP8266 停留在透传模式，后续 MQTT 的 `AT+CIPSEND=159` 会返回 `ERROR` (因为仍认为自己在透传中)。修复：`cleanup` 标签中空闲 2s 确保 `+++` 时序可靠，`CIPMODE=0` 重试 3 次，最后发 `AT\r\n` 验证退出。

15. **wttr.in 响应解析陷阱** — API 返回格式如 `Light Rain, Mist +19°C`。问题三重：(1) HTTP 响应头包含 `\r\n\r\n` 但不一定在预期位置，改用从末尾搜索 `+数字` 模式定位天气数据行；(2) 描述长度超过 16 字节 buf 时解析指针卡在截断处未跳到 `+`，导致温度读 0——修复为截断后自动 skip 到 `+`；(3) 原始响应含中文/非 ASCII 字符如 `°`，SSD1306 字库无法显示，已做 ASCII 映射。

---

## 完整文件变更清单

| 文件 | 变更类型 | 说明 |
|------|---------|------|
| `Drivers/BSP/ONENET/onenet.h` | 修改 | 物模型 Topic 宏（含 get/get_reply）、函数签名 `uint8_t` |
| `Drivers/BSP/ONENET/onenet.c` | 重写 | 物模型 JSON 格式、属性名、value 包裹、bool 类型、属性设置/获取响应、接收轮询 |
| `Drivers/BSP/MQTT/mqtt.h` | 修改 | 新增 `MQTT_PublishJson`、`MQTT_CheckReceive` |
| `Drivers/BSP/MQTT/mqtt.c` | 修改 | 纯 JSON 发布、`MQTT_FindPublish` 逐块扫描、AT 残留自动清理、SUBACK 返回码检查 |
| `Drivers/BSP/ESP8266/esp8266.c` | 修改 | HTTP GET 改为透传模式、PDD NTP 解析、wttr.in 天气解析 |
| `Drivers/BSP/ESP8266/esp8266.h` | 修改 | `ESP8266_GetWeather` 签名调整 (city/desc/temp) |
| `Drivers/BSP/OLED/oled_app.c` | 重写 | 4 页面重构（主页天气/网络/系统/传感器）、天气短英文映射 |
| `Drivers/BSP/OLED/oled_app.h` | 修改 | 页数 3→4、新增 OLED_APP_SetWeather |
| `User/freertos_demo.c` | 修改 | NTP + 天气获取、WK_UP 刷新、断线重试、OLED 状态推送 |
| `User/freertos_demo.h` | 修改 | 导出 g_temperature/g_humidity 全局变量（供 onenet.c 属性获取使用） |
| `Drivers/BSP/USART2/usart2.h` | 修改 | DMA 缓冲宏、`hdma_usart2_rx`、新函数声明 |
| `Drivers/BSP/USART2/usart2.c` | 重写 | 中断单字节→DMA+IDLE 循环接收、环形缓冲消费、半满/全满/IDLE 三路径 |
| `Drivers/SYSTEM/usart/usart.c` | 修改 | MspInit 追加 DMA1_Ch6 初始化；RxCpltCallback USART2 分支改为 DMA 消费 |
| `User/stm32f1xx_it.c` | 修改 | 新增 `DMA1_Channel6_IRQHandler` |

# DDC Studio 网页版上位机

这是配合 `DDC_Monitor_Emulator` 固件使用的网页工具，通过 **Web Serial API**
连接 CH32V203 的 USART1（PA9 TXD / PA10 RXD）。

## 启动

Web Serial 需要安全上下文。推荐通过 localhost 打开：

1. 双击 `start_server.bat`，或在命令行执行：

   ```powershell
   python server.py
   ```

2. 浏览器会自动打开 `http://localhost:8000/`；
3. 使用 Chrome 或 Edge，点击“连接串口”，选择对应的 USB 串口；
4. 串口参数固定为 **115200 8N1**。

如果浏览器没有自动打开，手动访问 `http://localhost:8000/`。

## 功能

### 连接与设备信息

- 读取协议版本、固件版本、Flash 活动槽、保存序号、配置来源；
- 显示下游 SCDC 转发状态：成功次数 / 尝试次数、最近结果、错误原因和
  PB8/PB9 当前电平；
- “测试下行 I²C”按钮：不依赖 GPU，主动发送 `START 0xA8 0x20 STOP`，
  只写寄存器指针，不修改 SCDC 寄存器，并返回测试结果码；
- 从 MCU 读取当前配置；
- 载入内置默认配置到表单；
- 从 Flash 重新加载；
- 脉冲 HPD（低 100 ms 后释放）。

### EDID 编辑

- 256 字节 EDID 十六进制编辑；
- 每行 16 字节，支持直接从文件导入 `.bin`；
- 支持导入纯十六进制文本；
- 支持导出 256 字节 `.bin`；
- 一键修复 Block 0 / Block 1 校验和；
- 快捷修改厂商 PNP ID、产品码、序列号、生产周/年、产品名称、序列号字符串；
- 实时解析 EDID 身份信息、名称、序列号、CTA 扩展信息与校验状态。

### DDC/CI

- 当前亮度、最大亮度；
- 当前对比度、最大对比度；
- DDC/CI 能力字符串（最多 512 ASCII 字节）；
- 可编辑的 VCP 特性表（最多 48 条）；
- 支持从能力字符串的 `vcp(...)` 自动生成 VCP 列表；
- 每条 VCP 可设置代码、类型、最大值、当前值；
- 警告提示是否声明 `vcp(10 12)`。

### HDCP / SCDC

- BKSV 5 字节；
- BCAPS、HDCP2Version；
- SCDC Sink Version、TMDS_CONFIG 默认值、CONFIG_0 默认值；
- BKSV 1/0 位平衡检查。

### 操作流程

- **应用到 RAM**：`SET_CONFIG` → `HPD_PULSE`，立即生效但断电丢失；
- **保存到 Flash**：`SET_CONFIG` → `SAVE_CONFIG`，固件使用双槽交替保存 + 序号 + CRC32，保存完成后自动脉冲 HPD；
- **读取设备配置**：从 MCU RAM 读取 1084 字节配置。

## 串口协议

帧格式：

```text
AA 55 CMD LEN_L LEN_H PAYLOAD CRC16_L CRC16_H
```

- 多字节整数为小端；
- CRC16 为 CCITT-FALSE（poly=0x1021，init=0xFFFF），覆盖 `CMD + LEN + PAYLOAD`；
- 响应命令号 = 请求命令号 | 0x80；
- 响应 payload 第 1 字节是状态码，后面是数据。

`GET_INFO` 响应在状态码之后的数据（固件 1.1 起；偏移 16/17 从 1.3 起）：

| 偏移 | 长度 | 字段 |
|---:|---:|---|
| 0 | 1 | 协议版本 |
| 1 | 1 | 固件主版本 |
| 2 | 1 | 固件次版本 |
| 3 | 2 | 配置长度（小端） |
| 5 | 1 | Flash 活动槽，0/1，0xFF=未保存 |
| 6 | 4 | 保存序号（小端） |
| 10 | 1 | 是否来自 Flash |
| 11 | 2 | SCDC 下行尝试次数（小端） |
| 13 | 2 | SCDC 下行成功次数（小端） |
| 15 | 1 | 最近结果：0=待完成/未触发，1=成功，2=失败 |
| 16 | 1 | 最近错误：1=地址 NACK，2=数据 NACK，3=超时，4=启动超时/总线不空闲，5=队列/参数错误 |
| 17 | 1 | PB8/PB9 当前电平：bit0=SCL，bit1=SDA，1 为高电平 |

命令：

| 命令 | 值 | 方向 | 说明 |
|---|---:|---|---|
| GET_INFO | 0x01 | PC → MCU | 读取设备信息 |
| GET_CONFIG | 0x02 | PC → MCU | 读取 1084 字节配置 |
| SET_CONFIG | 0x03 | PC → MCU | 写入 1084 字节配置到 RAM |
| SAVE_CONFIG | 0x04 | PC → MCU | 保存当前配置到 Flash |
| GET_EDID | 0x05 | PC → MCU | 读取 256 字节 EDID |
| SET_EDID | 0x06 | PC → MCU | 写入 256 字节 EDID 到 RAM |
| LOAD_CONFIG | 0x07 | PC → MCU | 从 Flash 加载并脉冲 HPD |
| HPD_PULSE | 0x08 | PC → MCU | 脉冲 HPD |
| GET_DEFAULT_CONFIG | 0x09 | PC → MCU | 读取内置默认配置 |
| TEST_DOWNSTREAM | 0x0A | PC → MCU | 向下游 `0x54` 同步发送地址和寄存器指针 `0x20`，返回 1 字节结果码 |

配置 payload 1084 字节布局：

| 偏移 | 长度 | 字段 |
|---:|---:|---|
| 0 | 4 | magic = `0x31434444`（内存字节 `44 44 43 31`，即 "DDC1"） |
| 4 | 2 | 当前亮度 |
| 6 | 2 | 最大亮度 |
| 8 | 2 | 当前对比度 |
| 10 | 2 | 最大对比度 |
| 12 | 5 | HDCP BKSV |
| 17 | 1 | HDCP BCAPS |
| 18 | 1 | HDCP2Version |
| 19 | 1 | SCDC Sink Version |
| 20 | 1 | SCDC TMDS_CONFIG 默认值 |
| 21 | 1 | SCDC CONFIG_0 默认值 |
| 22 | 2 | 能力字符串长度（0~512，小端） |
| 24 | 1 | VCP 条目数量（0~48） |
| 25 | 3 | 保留，填 0 |
| 28 | 512 | 能力字符串，零填充 |
| 540 | 256 | EDID |
| 796 | 288 | VCP 条目，每条 6 字节：code(1), type(1), current(u16 小端), maximum(u16 小端) |

## 注意

- Web Serial 目前只支持 Chromium 系浏览器（Chrome / Edge）；
- 串口必须能访问，且没有被其他串口助手占用；
- 保存到 Flash 时固件会拉低 HPD 并暂停 DDC 轮询，保存完成后重新释放 HPD；
- 亮度/对比度只是 MCU 内部虚拟寄存器，不会改变真实采集画面；
- 固件内置默认配置现在是 **MAG 255F X24 真机能力字符串 + 真机 VCP 返回值**；
- 不同品牌/型号时，请修改 EDID、能力字符串和 VCP 表；能力字符串可用“从能力字符串生成 VCP 列表”辅助建立条目，再按真机抓包校正类型和数值；
- SCDC 状态位改为分阶段更新：配置后约 15 ms 出现时钟检测，约 45 ms 出现通道锁定/加扰状态（TIM2 粗略毫秒）。
- 固件 1.3 起，PB8/PB9 直接用 GPIO 软件 I²C 主机把显卡对 `0x54` 的写事务透传给下游采集卡或真实显示器，不再依赖 I²C1 重映射；固件 1.5 改为同步位操作，并在下行写期间临时拉低上游 SCL 暂停 GPU，写完再释放。
- “测试下行 I²C”会占用一次 SCDC 尝试/成功计数，但不会修改采集卡寄存器；它用来验证 MCU→PB8/PB9 的波形和 `0x54` 地址 ACK。结果码：0=都 ACK，1=地址 NACK，2=指针 NACK，3=总线不是高电平，4=SCL 超时。
- 下行线上地址字节为 `0x54 << 1 = 0xA8`；SCDC 写事务的格式是 `START 0xA8 数据... STOP`。
- 网页的“SCDC TMDS_CONFIG 默认值”和“CONFIG_0 默认值”仍只初始化 MCU 内部模拟寄存器；真正发给下游的是显卡运行时写入的 SCDC 值。

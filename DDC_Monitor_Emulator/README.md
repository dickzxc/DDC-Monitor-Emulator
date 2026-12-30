# CH32V203C8T6 DDC 显示器模拟固件

当前固件版本：**1.5**

本工程在 **显卡侧 DDC（PB10/PB11）** 上模拟一台 MAG 255F X24 显示器，  
并在 **显示器/采集卡侧 DDC（PB8/PB9）** 上作为 I²C 主机，把显卡发出的  
SCDC 寄存器写入透传给下游采集卡或真实显示器。

## 引脚

| MCU 引脚 | 功能 | 本工程配置 |
|---|---|---|
| PB10 | 显卡侧 DDC SCL / I2C2_SCL | 浮空输入，读取主机时钟 |
| PB11 | 显卡侧 DDC SDA / I2C2_SDA | 开漏输出，外部 5 V 上拉 |
| PA15 | HPD 控制，经 2N7002 反相 | PA15=1 拉低 HPD；PA15=0 释放，HPD 被上拉为高 |
| PB8 | 显示器侧 SCL | GPIO 软件 I²C 主机，开漏输出 |
| PB9 | 显示器侧 SDA | GPIO 软件 I²C 主机，开漏输出 |
| PA9 | USART1_TX / 配置串口 | 连接 USB 转串口的 RXD |
| PA10 | USART1_RX / 配置串口 | 连接 USB 转串口的 TXD，共地 |

上电流程：

1. 初始化时 PA15 输出高，HPD 保持低；
2. 初始化 EDID、DDC/CI、SCDC、HDCP 寄存器；
3. 延时 50 ms 后 PA15 输出低，释放 HPD 为高；
4. 主循环持续运行软件 I²C 从机、SCDC 下行转发和 USART1 配置协议。

> PB10/PB11 是 CH32V203 的 5 V 容忍 FT 引脚，但 DDC 总线必须有外部上拉，且不要打开内部 3.3 V 上拉。

## 为什么用软件 I²C

PB10/PB11 对应硬件 I2C2。但一个 CH32V203 硬件 I²C 从机最多只有两个自身地址：

- `OADDR1`
- `OADDR2`（双地址模式）

本固件要同时响应四个 7 位地址：

```text
0x50  EDID
0x37  DDC/CI
0x54  SCDC
0x3A  HDCP 能力读取
```

而显卡只接在 PB10/PB11 这一路 I2C2 上，所以本工程把 PB10/PB11 配成普通 GPIO 开漏，
用软件状态机识别四个地址。接线仍然是 PB10/PB11，不需要改动硬件。

如果以后只需要 `0x50 + 0x37` 两个地址，可以改成硬件 I2C2 双地址从机版本。

## 模拟内容

### 0x50 EDID

- 使用 `User/edid_mag255f.c` 中的 256 字节 EDID；
- 内容从 `xsqsj.txt` 提取，是 **MAG 255F X24** 的 EDID；
- 支持主机写地址指针后重复 START 读取；
- 默认读地址指针为 0；
- 地址指针自动递增，128 字节基础块和 CTA 扩展块都能正确返回。

### 0x37 DDC/CI

- 初始亮度：**50 / 100**
- 初始对比度：**50 / 100**
- 支持 `Get VCP 0x10`（亮度）、`Get VCP 0x12`（对比度）
- 支持 `Set VCP 0x10`、`Set VCP 0x12`，写入后在内部保存，后续 Get 返回新值
- 支持 `Capabilities Request 0xF3`
- 默认能力字符串来自真实 MAG 255F X24（Windows DDC/CI API 实测，共 247 字节）
- 默认 VCP 表也按真实 MAG 255F X24 配置：0x02、0x04、0x05、0x08、0x14、0x16、0x18、0x1A、0x52、0x60、0x62、0x6C、0x6E、0x70、0xCC、0xD6、0xDF、0xE6
- 对于未在 VCP 表中声明的代码，Get VCP 返回 Unsupported VCP
- DDC/CI 写请求解析校验，主机写 `0x6E` 地址后的数据和校验按 XOR 检查
- DDC/CI 读回复按真实显示器格式返回 11 字节，回复校验以 `0x50` 为种子

亮度/对比度只是虚拟寄存器，**不会改变采集卡或采集画面的实际亮度**。Twinkle Tray 会认为显示器支持 DDC/CI。

### 0x54 SCDC

- 默认 `0x20 TMDS_CONFIG = 0x00`
- 主机写 `0x20 = 0x03` 后保存
- 状态位分阶段更新，而不是在同一笔 DDC 事务里立即置位：
  - 写入 SCDC 配置后约 15 ms 置位 `0x40` 的时钟检测位
  - 约 45 ms 后置位 `0x21` 加扰状态和 `0x40` 的三路 TMDS 锁定位
- `0x30 CONFIG_0` 默认返回 `0x00`
- 支持寄存器指针自动递增读写

### 0x54 SCDC 下行透传

当 `0x50/0x37/0x3A/0x54` 完全由 MCU 模拟时，显卡的 SCDC 写入只会到达
MCU，下游采集卡会一直保持上电默认的未加扰状态。这样 1080p120 等低于
340 MHz 的模式可以接收，但 1080p240、1440p144 等高于 340 MHz 的模式会
因为采集卡不知道源端已经启用加扰而无法锁定。

当前固件通过 PB8/PB9 的同步软件 I²C 主机补齐这条路径：

- 固件 1.3 起不再依赖 I2C1 重映射，直接把 PB8/PB9 配成普通 GPIO 开漏，
  用 `Delay_Us()` 做约 100 kHz 软件 I²C 主机；
- 线上地址字节固定为 `0x54 << 1 = 0xA8`；
- 只监听显卡侧 `0x54` 的 **写事务**，在 STOP 时把
  “寄存器指针 + 数据”原样同步发送到下游 `0x54`；
- 例如显卡写 `0x20 = 0x03`，下游采集卡也会收到
  `START 0x54W 0x20 0x03 STOP`；
- `0x50` EDID、`0x37` DDC/CI、`0x3A` HDCP 不会转发，因此不会和采集卡
  或真实显示器的 `0x50` 从机地址冲突；
- 固件 1.5 改为同步发送。显卡写完 `0x20` 后约 120 µs 就会读取 `0x30`，
  所以在开始下行写之前，MCU 先临时拉低显卡侧 SCL（PB10），暂停 GPU，
  写完后再释放。这样既不依赖 TIM3，也不会漏掉紧随其后的 SCDC 读取；
- 每次下行写通常只有 2～3 字节，约 200～300 µs；超时会自动释放上游 SCL；
- 下游无应答或总线超时会计入失败计数，不会影响显卡侧 DDC 的正常应答；
- 目前只处理以 STOP 结束的显卡 SCDC 写事务；以重复 START 紧接读操作的
  非典型写事务不会转发。

电气注意：

- DDC 总线需要外部上拉到 5 V，MCU 不要打开内部 3.3 V 上拉；
- CH32V203 的 PB8/PB9 是 FT（5 V 容忍）开漏引脚，可直接挂在带外部
  5 V 上拉的 DDC 总线上；
- PB8/PB9 与下游设备必须共地；
- 2N7002 双向电平转换本身不会产生高电平，**3.3 V 低压侧和 5 V 高压侧
  都必须有上拉电阻**；只有 MOSFET 没有上拉时，PB8/PB9 同样会一直是低电平；
- 显卡侧正常不代表采集卡侧可以省略上拉：GPU 是 HDMI 源端，通常已经提供
  5 V DDC 上拉；采集卡是 HDMI 接收端，通常没有源端上拉。而且显卡侧 MCU
  是从机，采集卡侧 MCU 是主机，主机在发 START 前必须先读到总线为高；
- 如果板上没有 DDC 上拉，需要在下行总线两侧补上拉，否则软件 I²C 也无法
  产生高电平。

网页“设备信息”里会显示 `SCDC 下行` 的成功/尝试次数、失败原因以及
PB8/PB9 当前电平，用于确认下游采集卡是否对 `0x54` 写了 ACK。

网页还提供“**测试下行 I²C**”按钮：不依赖显卡，主动发送
`START 0xA8 0x20 STOP`。这里 `0x20` 只是 SCDC 的寄存器指针（TMDS_CONFIG），
后面没有数据字节，因此不会修改采集卡寄存器。测试会占用一次 SCDC 尝试/成功
计数，并通过串口返回测试结果：0=都 ACK，1=地址 NACK，2=寄存器指针 NACK，
3=总线不是空闲高电平，4=SCL 超时。

### 0x3A HDCP

按显示器抓包中的能力值模拟：

| 寄存器 | 值 |
|---|---|
| `0x00..0x04` BKSV | `0E AD C8 C5 8F` |
| `0x40` BCAPS | `0x81` |
| `0x50` HDCP2Version | `0x04`（声明支持 HDCP 2.2） |

写入 AKSV/An 会被 ACK 但不会真正执行 HDCP 认证。**本固件只模拟能力读取，不做完整 HDCP 1.4/2.2 认证和加密。**

## 串口配置与掉电保存

USART1 使用 PA9(TXD)/PA10(RXD)，固定 **115200 8N1**，与网页上位机
`../DDC_Web` 配套。

- 帧格式：`AA 55 CMD LEN_L LEN_H PAYLOAD CRC16_L CRC16_H`
- CRC16/CCITT-FALSE，覆盖 `CMD + LEN + PAYLOAD`
- 支持命令：读取设备信息、读取/写入 1084 字节配置、读取/写入 EDID、
  保存到 Flash、从 Flash 加载、脉冲 HPD、读取内置默认配置、下行 I²C 测试
- 配置内容包括：EDID 256 字节、DDC/CI 当前/最大亮度与对比度、
  DDC/CI 能力字符串（最大 512 字节）、最多 48 条 VCP 表、
  HDCP BKSV/BCAPS/HDCP2Version、SCDC 初始寄存器

`GET_INFO` 的扩展字段（固件 1.1 起；偏移 16/17 从 1.3 起）：

| 数据偏移 | 长度 | 字段 |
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

Flash 存储：

- 使用 CH32V203 内部 Flash 的最后两个 4 KB 页：
  - Slot A：`0x0800E000`
  - Slot B：`0x0800F000`
- 链接脚本将代码 Flash 限制为 56 KB，避免固件占用存储页
- 每次保存写另一个槽，带递增序号和 CRC32
- 新槽校验通过后才成为有效配置；保存过程中断电，旧槽仍有效
- 当前配置默认 50/100（亮度、对比度），可通过网页任意修改

详细串口协议和网页使用方法见 `../DDC_Web/README.md`。

## 编译

### MounRiver Studio 3

1. 用 MounRiver Studio 3 打开本目录的 `.project`；
2. 选择工程 `CH32V203C8T6`；
3. 点击 Build；
4. 通过 WCH-Link 下载 `obj/CH32V203C8T6.hex`（MRS 生成）。

本工程使用 MounRiver Studio 3 自带的 WCH CH32V203C8T 模板，新增文件：

```text
User/ddc_sim.c
User/ddc_sim.h
User/edid_mag255f.c
User/edid_mag255f.h
User/device_config.h
User/config_store.c
User/config_store.h
User/uart_protocol.c
User/uart_protocol.h
User/timebase.c
User/timebase.h
User/scdc_forward.c
User/scdc_forward.h
```

### 命令行编译

本机 MounRiver Studio 3 更新后工具链路径：

```text
D:\CHCHCH\MounRiver_Studio3\MRSResources\components\WCH\Toolchain\RISC-V Embedded GCC15\bin
```

执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

如果工具链安装位置不同，修改 `build.ps1` 的 `-Toolchain` 参数。

输出：

```text
build_cli/DDC_Monitor_Emulator.elf
build_cli/DDC_Monitor_Emulator.hex
build_cli/DDC_Monitor_Emulator.bin
build_cli/DDC_Monitor_Emulator.map
```

当前构建大小约：

```text
text    data    bss
12080     12   9444
```

## 验证建议

1. 先只给 MCU 上电，用万用表/示波器确认 PA15 初始化 50 ms 后由高变低，HPD 被释放为高；
2. 用逻辑分析仪抓 PB10/PB11：
   - 主机读 `0x50` 时应看到完整 256 字节 EDID；
   - 主机访问 `0x37` 时应看到 `Get VCP 0x10/0x12` 的 ACK 和 11 字节回复；
   - 主机访问 `0x54` 时 `0x20` 写 `0x03` 应被 ACK；
   - 主机访问 `0x3A` 时应返回 `0E AD C8 C5 8F`、`81`、`04`；
3. 用 Twinkle Tray 打开“显示器 2”，预期能看到 DDC/CI 和亮度/对比度滑块；
4. 主机读取 EDID 后如果识别为 `MAG 255F X24`，说明 EDID 和 HPD 已生效。
5. 用逻辑分析仪抓 PB8/PB9：显卡写 `0x54 0x20 0x03` 后，应看到 MCU 向
   下游发出地址 `0xA8`、数据 `0x20 0x03`；网页刷新设备信息后
   `SCDC 下行` 应显示成功次数增加。

## 当前限制

- PB8/PB9 目前只转发 SCDC（0x54）写事务，不转发 EDID、DDC/CI 和 HDCP；
- SCDC 下行没有让 MCU 读取采集卡的真实状态位，显卡读到的 0x21/0x40
  仍来自 MCU 的本地模拟；
- 如果显卡没有在进入高刷模式时重新写 SCDC 0x20，MCU 也不会主动产生
  新的 SCDC 写；
- 亮度/对比度只改变 MCU 内部变量，不影响真实画面；
- HDCP 只有能力读取，没有完整认证；
- 没有实现 HPD 输入检测，PA15 只作 HPD 输出控制；
- DDC/CI 能力字符串和 VCP 表默认按 MAG 255F X24 真机配置，可在网页中替换为其他品牌；
- 修改 EDID 后需要脉冲 HPD（网页“应用到 RAM”和“保存到 Flash”会自动执行）；
- 保存 Flash 期间 HPD 会被拉低约数十毫秒，DDC 轮询暂停，保存完成后恢复。

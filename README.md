# CH32V203 DDC Monitor Emulator

基于 **CH32V203C8T6** 的 HDMI DDC 显示器模拟器，以及配套的 Web Serial 网页上位机。

它让 GPU 把本机识别为一台真实显示器（默认 MAG 255F X24），同时把显卡发出的 **SCDC 写操作透传给下游采集卡或真实显示器**。这样采集卡在接收高于 340 MHz TMDS 的高刷新率信号时，能正确进入加扰/高速接收模式。

当前版本：**v1.5**  
已验证：采集卡可正常采集 **1080p240**。

## 原理

```text
GPU / 显卡
   │  DDC: EDID / DDC-CI / HDCP / SCDC
   ▼
CH32V203C8T6
   ├─ PB10/PB11：软件 I²C 从机，模拟完整显示器
   └─ PB8/PB9 ：软件 I²C 主机，转发 SCDC 写
         │
         ▼
采集卡输入端 DDC 或真实显示器 DDC
```

- GPU 侧地址：`0x50` EDID、`0x37` DDC/CI、`0x54` SCDC、`0x3A` HDCP 能力读取；
- 下游只转发显卡对 `0x54` 的写事务，线上地址字节为 `0xA8`（`0x54 << 1`）；
- 例如 GPU 写 `0x20 = 0x03`，MCU 会向下游发送 `START 0xA8 0x20 0x03 STOP`，使下游启用 TMDS 加扰；
- 转发时先临时拉低 GPU 侧 SCL，写完再释放，避免漏掉 GPU 随后约 120 µs 后对 `0x30` 的读取；
- EDID、DDC/CI、HDCP 不需要透传给采集卡。GPU 读取的是 MCU 模拟的 EDID/DDC-CI/HDCP；采集卡只负责接收视频并对 SCDC 写作出应答。

## 硬件

| MCU 引脚 | 功能 | 说明 |
|---|---|---|
| PB10 | 显卡侧 DDC SCL | 浮空输入，软件 I²C 从机 |
| PB11 | 显卡侧 DDC SDA | 开漏输出，软件 I²C 从机 |
| PB8 | 采集卡/显示器侧 SCL | GPIO 软件 I²C 主机，开漏 |
| PB9 | 采集卡/显示器侧 SDA | GPIO 软件 I²C 主机，开漏 |
| PA15 | HPD 控制 | 经 2N7002 反相：输出高拉低 HPD，输出低释放 HPD |
| PA9 | USART1_TX | 配置串口，115200 8N1 |
| PA10 | USART1_RX | 配置串口，115200 8N1 |

采集卡侧 DDC 使用 2N7002 双向电平转换时，**3.3 V 低压侧和 5 V 高压侧都必须有上拉电阻**。参考电路见 [docs/hardware/i2c-level-shifter.png](docs/hardware/i2c-level-shifter.png)。

> 图中的网络标号只是板级通道命名，不代表 MCU 外设编号。固件固定使用 GPU 侧 **PB10/PB11**、采集卡侧 **PB8/PB9**。接线时请以 MCU 引脚为准。

## 快速开始

1. 下载 [release/DDC_Monitor_Emulator_v1.5.hex](release/DDC_Monitor_Emulator_v1.5.hex)，使用 WCH-Link 下载到板子；
2. 运行 `DDC_Web/start_server.bat`，或运行 `python DDC_Web/server.py`，浏览器打开 `http://localhost:8000/`；
3. 使用 **Chrome 或 Edge** 打开，点击“连接串口”，串口参数固定为 115200 8N1；
4. 网页中可以读取/修改 EDID、DDC/CI 能力字符串、VCP 表、HDCP/SCDC 参数，并保存到 Flash；
5. 点击“测试下行 I²C”可验证 MCU→PB8/PB9 和下游 `0x54` 的通信，随后切换显卡输出到 1080p240 / 1440p144 测试采集卡。

## 功能

- 默认 EDID、DDC/CI 能力字符串和 VCP 返回值来自 MAG 255F X24 真机数据；
- GPU 侧完整模拟 EDID、DDC/CI、HDCP 能力读取和 SCDC；
- SCDC 写透传，支持采集卡高刷新率输入；
- SCDC 状态位分阶段更新；
- Web Serial 网页上位机可配置不同品牌显示器的 EDID、能力和 VCP；
- 配置保存在 MCU 内部 Flash 的最后两个 4 KB 页，双槽交替 + 序列号 + CRC32；
- 串口配置协议、数据保存、HPD 脉冲、内置默认配置、下行 I²C 测试。

详细说明：

- [固件说明、串口协议和 Flash 布局](DDC_Monitor_Emulator/README.md)
- [网页上位机说明](DDC_Web/README.md)

## 构建

### MounRiver Studio 3

打开 `DDC_Monitor_Emulator/.project`，选择工程 `CH32V203C8T6` 并编译。

### 命令行

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\DDC_Monitor_Emulator\build.ps1
```

如果工具链位置不同，使用 `-Toolchain` 参数指定 MounRiver 的 RISC-V GCC `bin` 目录。构建输出位于 `DDC_Monitor_Emulator/build_cli/`，该目录不上传到仓库；发布文件在 `release/`。

## 已验证环境

- MCU：CH32V203C8T6；
- 固件：v1.5，编译结果 `text 12080 / data 12 / bss 9444`；
- 下游 SCDC 测试：地址 `0xA8`、寄存器指针 `0x20` 均 ACK；
- 实际测试：采集卡可正常接收 1080p240 视频。

## 限制

- HDCP 只模拟能力读取，不执行完整 HDCP 1.4/2.2 认证；不支持 HDCP 加密内容；
- DDC/CI 亮度/对比度只修改 MCU 内部变量，不控制采集卡或真实面板；
- EDID、DDC/CI、HDCP 不向下游转发，这是当前采集卡高刷方案的预期设计；
- 仅转发以 STOP 结束的 SCDC 写事务；使用重复 START 的 SCDC 写不转发；
- HPD 只控制 GPU 侧，不读取下游 HPD；
- 显卡 EDID 中声明的模式是否可用，还取决于显卡、采集卡和线材能力。

## 目录

```text
DDC_Monitor_Emulator/   CH32V203 固件源码与 MounRiver 工程
DDC_Web/                Web Serial 网页上位机
release/                v1.5 HEX/BIN 和 SHA256
docs/hardware/          2N7002 I²C 电平转换参考图
```

## 第三方说明

本仓库包含 WCH CH32V20x 外设库及其原始版权声明；默认 EDID 和能力数据用于与 MAG 255F X24 显示器兼容性测试，相关商标归其权利人所有。

本仓库目前未单独指定开源许可证。

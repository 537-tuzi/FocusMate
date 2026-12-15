# FocusMate —— 基于 BearPi-HM Nano 的专注计时器

> Hi3861 (OpenHarmony 1.0 liteOS-M) 上的多模块 IoT 小整机：**温湿度实时采集 + 专注倒计时状态机 + OLED 状态面板 + 阈值/事件蜂鸣提醒**，全部驱动自研、无第三方传感器库。
>
> **状态：F1–F4 与连续运行测试全部实机验收通过（2026-12-15），正式版 25 分钟时长。**

| 功能 | 说明 | 状态 |
|---|---|---|
| **F1 温湿度采集** | AHT20（I²C @400kHz），2s 周期采样，CRC 校验 + 连续失败自动软复位自愈 | ✅ 实机验收 |
| **F2 专注计时** | 板载按键 F1（短按开始/暂停、长按复位），四状态机 IDLE/FOCUS/PAUSE/DONE，tick 差值计时无漂移 | ✅ 实机验收 |
| **F3 OLED 面板** | 0.96" SSD1306（SPI），四行布局：状态 / 倒计时 / 温湿度 / 告警，脏检查刷新（内容不变不写总线） | ✅ 实机验收 |
| **F4 声音提醒** | 计时完成 3 短鸣、阈值越界 1 短鸣（边沿触发 + 60s 冷却），非阻塞时序 | ✅ 实机验收（2026-12-10） |
| **异常自检** | 传感器拔出/故障 → SENSOR ERR 提示 + LED 常亮；开机 LED 快闪 5 下 + I²C 总线扫描自检 | ✅ 实机验收 |

## 硬件

| 器件 | 型号 | 接口 |
|---|---|---|
| 主控 | BearPi-HM Nano（Hi3861V100，OpenHarmony 1.0） | — |
| 温湿度 | AHT20 | I²C1（GPIO0=SDA / GPIO1=SCL，400kHz） |
| 显示 | 0.96" SSD1306 OLED（**8 针 SPI 版**） | 软件 SPI：CLK=GPIO10 / MOSI=GPIO9 / DC=GPIO14 / CS=GPIO12 |
| 按键 | 板载 F1 | GPIO11（内部上拉，按下为低） |
| 蜂鸣器 | DFR0032（高电平触发） | GPIO7（底板丝印 GPIO02 孔） |
| LED | 板载 | GPIO2（告警指示 + 开机自检） |

⚠️ **引脚避坑**：Hi3861 的 **GPIO3/GPIO4 是调试串口 UART0 TX/RX**（见 `app_io_init.c`），外设严禁占用——本项目初版 OLED DC 曾误用 GPIO3，导致串口"假死"，详见 [docs/FocusMate_调试全记录.md](docs/FocusMate_调试全记录.md)。

## 软件架构

单任务 20ms 主循环，全模块非阻塞；模块间只传 `FmEnvData` 单一数据结构，依赖单向无环：

```
focusmate.c ──── 应用编排（采样/渲染/告警调度）
   ├── fm_oled_ui   显示层：四行布局 + 定宽补齐 + 脏检查刷新
   ├── fm_env_alert 阈值告警：边沿触发 + 60s 冷却 + LED 指示
   ├── fm_beeper    蜂鸣时序：非阻塞 200ms 通断序列
   ├── fm_timer_sm  四状态计时状态机（tick 时间戳校正）
   ├── fm_button    按键去抖（40ms）+ 短/长按事件
   └── fm_aht20     AHT20 驱动：CRC 校验 + 连续失败软复位自愈
共用：fm_log.h（编译期开关日志）/ fm_shared.h（FmEnvData 数据模型）
```

OLED 驱动说明：SDK 1.0 的硬件 SPI 底层未实现（链接期缺 `hi_spi_*`），故自研 **GPIO 软件模拟 SPI**（Mode 0，MSB 先行），配合 UI 层脏检查，刷新负载完全可控。

## 目录结构

```
focusmate/   全部源码（BUILD.gn + 9 组模块 .c/.h）
docs/        开发交接文档（项目规划/验收清单）+ 调试全记录（14 个问题的根因-修复-证据）
```

> 可直接烧录的固件（`Hi3861_wifiiot_app_allinone.bin`）与官方引脚图随项目资料本地留存，仓库只含源码与文档。

## 构建与烧录

构建环境：Ubuntu（虚拟机即可）+ [bearpi-hm_nano](https://gitee.com/bearpi/bearpi-hm_nano) 源树 + gcc_riscv32 7.3.0 / gn 1523 / ninja 1.9.0。

```bash
# 1. 源码放入源树样例目录
cp -r focusmate ~/project/bearpi-hm_nano/applications/BearPi/BearPi-HM_Nano/sample/
# 2. 编译（ BUILD.gn 已含头文件路径，无需改动源树其他部分 ）
cd ~/project/bearpi-hm_nano && python3 build.py BearPi-HM_Nano
# 3. 产物
out/BearPi-HM_Nano/Hi3861_wifiiot_app_allinone.bin   # HiBurn 经 CH340 串口烧录（勾选 Auto burn + Verify）
```

## 调试亮点（完整过程见 [docs/FocusMate_调试全记录.md](docs/FocusMate_调试全记录.md)）

1. **串口"随机假死"排查**：上电后日志随机中断，曾误判为 RAM 临界。用 HEX 模式抓串口字节形态（正常 ASCII → 突变 0x00 长流）+ 分级启动宏 + LED 双通道标记，最终在 vendor `app_io_init.c` 找到官方 mux 定义：**GPIO3/4 = UART0 TX/RX**，与 OLED DC 脚冲突——系统从未崩溃，是调试通道被外设抢占了。
2. **AHT20 CRC 差一字节**：传感器 ACK 正常但数据全被拒收。三层递进（总线电平探针 → 借板载 NFC 地址做总线扫描对照 → RAW 原始帧打印），发现数据本身完全合理，最后对 5 组实测样本穷举 CRC 变体，确认**该模块 CRC 覆盖含状态字节共 6 字节**（与常见 datasheet 写法不同），一行参数修复。

## 验收记录

- ✅ **2026-12-15：F1–F4 与第 5 天连续运行（25 分钟自然倒计时全程无死机）全部验收通过**，正式版 25 分钟时长
- 过程档案：[docs/开发全过程记录.md](docs/开发全过程记录.md)（时间线/代码演进/验收矩阵）、[docs/FocusMate_调试全记录.md](docs/FocusMate_调试全记录.md)（14 个问题的根因-修复-证据）

## 可选扩展（未排期）

- SPI 屏 vs I²C 屏双驱动兼容、WiFi 数据上报

## 环境

- OpenHarmony 1.0（liteOS-M）/ Hi3861V100R001C00SPC025
- 工具链：gcc_riscv32 7.3.0 · gn 1523 · ninja 1.9.0
- 主体代码 ~1200 行 C（-Werror 全通过）

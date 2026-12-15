# FocusMate（BearPi-HM Nano / OpenHarmony 1.0）调试全记录

> 用途：课程报告"问题与解决"章节的一手素材库。按时间线记录每一次报错、定位手段、根因与修复，并附可复现的证据。
> 时间跨度：2026-11-05（环境搭建）→ 2026-11-19（烧录与外设接入）→ 2026-11-20（终极排障与验收）。
> 最终成果：F1 温湿度采集 / F2 按键计时状态机 / F3 OLED 状态展示 实机验收，告警链路实测触发；存档 commit `b43a4dd02`。

---

## 0. 结论速览（问题 → 根因 → 修复）

| # | 现象 | 真实根因 | 修复 | 验证方式 |
|---|---|---|---|---|
| 1 | build.py 报 `No option 'riscv32-unknown-elf-gcc_path'` | 自装 Ubuntu 无交叉编译器（官方镜像预装） | 装 gcc_riscv32 7.3.0（华为云直链） | `riscv32-unknown-elf-gcc -v` |
| 2 | `Can't find gn, install it please` | gn/ninja 未安装 | gn 1523 + ninja 1.9.0（注意文件是 `.tar`） | `gn --version` / `ninja --version` |
| 3 | gn 阶段 `Returned 127` | Ubuntu 22 只有 `python3`，老脚本调 `python` | `sudo apt install python-is-python3` | `python --version` |
| 4 | 打包阶段 `No module named 'Crypto'` / `'ecdsa'` | 固件打包脚本的 Python 依赖缺失 | `pip install pycryptodome ecdsa` | BUILD SUCCESS [198/198] |
| 5 | `fatal error: wifiiot_i2c.h: No such file or directory` | BUILD.gn 头文件路径按 3.x SDK 写，1.0 路径不同 | include_dirs 改为 `//kernel/liteos_m/components/cmsis/2.0`、`//base/iot_hardware/interfaces/kits/wifiiot_lite` | 对照官方 B5 例程的 BUILD.gn |
| 6 | `implicit declaration of 'IoTI2cInit'; did you mean 'I2cInit'?` | 1.0 SDK API 无 IoT 前缀，且 I²C 数据用结构体传参 | 改用 `I2cInit/I2cWrite/I2cRead` + `WifiIotI2cData{sendBuf/sendLen/receiveBuf/receiveLen}` | 从 `wifiiot_i2c.h` 源码抄签名 |
| 7 | 链接错误 `undefined reference to hi_spi_host_write / hi_spi_init` | **SDK 1.0 硬件 SPI 底层未实现**（半残功能，谁都调不通） | 改为 GPIO 软件模拟 SPI（bit-bang） | 屏幕点亮 |
| 8 | `'WIFI_IOT_GPIO_VAL_HIGH' undeclared` | 电平枚举名为 `WIFI_IOT_GPIO_VALUE0/1` | 替换枚举名 | 编译器提示即答案 |
| 9 | `'WIFI_IOT_IO_NAME_GPIO_2' undeclared` | 缺 `wifiiot_gpio_ex.h`（引脚名/复用宏在其中） | 补 include | 编译通过 |
| 10 | 注释 SYS_RUN 后 `'FocusMateStart' defined but not used`（-Werror） | 该函数仅被 SYS_RUN 引用 | 加 `__attribute__((unused))` | 编译通过 |
| 11 | **"随机卡死"：上电后串口在 SAMGR/hiview/wifi init 之后随机沉默或乱码** | **OLED DC 脚占用 GPIO3，与调试串口 UART0_TXD 冲突**（GPIO3/4=UART0 TX/RX，vendor `app_io_init.c` 官方 mux 实锤） | DC 改 GPIO14，GPIO3/4 永久让给串口 | HEX 抓包 + 屏幕仍正常 + 全链路日志贯通 |
| 12 | OLED 屏幕乱码（DC 改 GPIO13 试验时） | GPIO13 疑似与串口芯片走线冲突（且接线孔位易错） | 撤回 GPIO13，改定 GPIO14 | 屏幕恢复四行显示 |
| 13 | AHT20 `read failed` 循环（接线核对无误、传感器 ACK） | **本模块 CRC 覆盖"状态+湿度+温度"共 6 字节**，非 datasheet 常见的 5 字节写法 | `Crc8(&buf[1],5)` → `Crc8(buf,6)` | 5 组实测样本穷举全部命中，读数正常 |
| 14 | 减 RAM 尝试全部无效甚至更糟 | `usr_config.mk` 是 Kconfiglib 生成物（每次构建还原）；lwip 是预编译库改头文件无效；改 `app_main.c` 的 VAP 数有越界风险 | **全部 git 回厂，结论：1.0 SDK 不动 vendor 配置** | 回厂后问题唯一化，聚焦 #11 |

---

## 1. 阶段一：编译环境搭建（11-05）

自装 Ubuntu 22.04 虚拟机（非官方打包镜像），clone `gitee.com/bearpi/bearpi-hm_nano` 后连续触发 5 个环境错误：

```
No option 'riscv32-unknown-elf-gcc_path' in section: 'ndk'
Error: Can't find gn, install it please.
Script returned non-zero exit code ... Returned 127.
ModuleNotFoundError: No module named 'Crypto'
ModuleNotFoundError: No module named 'ecdsa'
```

修复链（华为云官方直链 + 清华 pip 源）：

```bash
wget https://repo.huaweicloud.com/harmonyos/compiler/gcc_riscv32/7.3.0/linux/gcc_riscv32-linux-7.3.0.tar.gz
wget https://repo.huaweicloud.com/harmonyos/compiler/gn/1523/linux/gn.1523.tar        # 注意是 .tar
wget https://repo.huaweicloud.com/harmonyos/compiler/ninja/1.9.0/linux/ninja.1.9.0.tar
sudo apt install -y python-is-python3
python3 -m pip install pycryptodome ecdsa scons setuptools -i https://pypi.tuna.tsinghua.edu.cn/simple
```

→ 首次 **BUILD SUCCESS [198/198]**。

> 经验：官方"clone 即编译"的说法隐含了预装工具链；自装环境需按报错逐层补齐 gcc_riscv32 / gn / ninja / python 命名 / python 库。

## 2. 阶段二：业务代码接入（11-19）

### 2.1 SDK 版本差异三连

| 报错 | 教训 |
|---|---|
| `wifiiot_i2c.h: No such file or directory` | 1.0 与 3.x 的目录结构不同；**以仓库内官方例程（B5_basic_i2c_nfc）的 BUILD.gn 为准** |
| `IoTI2cInit` → `I2cInit` | API 签名必须从源码头文件抄，不同版本命名/传参方式会变 |
| `undefined reference to hi_spi_host_write` | **硬件 SPI 在 1.0 SDK 中无底层实现**，抽象层是空壳 → 自研 bit-bang SPI |

### 2.2 bit-bang SPI 点屏（成功）

用 5 根 GPIO 手动翻转产生 SPI Mode 0 时序（MSB 先行，上升沿锁存），SSD1306 初始化序列 + 自制 5×8 字库。屏成功点亮四行 UI。

### 2.3 阶段性验收（11-19 晚）

- OLED 显示 `IDLE / 01:00 / SENSOR ERR / OK` ✓
- 按键 F1 状态机五步全对：FOCUS → PAUSE → FOCUS → DONE（1 分钟到点只触发一次）→ IDLE ✓

## 3. 阶段三："随机卡死"之谜（11-19 深夜 ~ 11-20，全程最大的一场戏）

### 3.1 现象

更换业务固件后，上电表现为"随机卡死"：日志有时停在 `wifi init success!`、有时停在 `hiview init success.` 中间、有时输出一串乱码后静止。**死点每次不同**，疑似 RAM 临界（`riscv32-unknown-elf-size`：data+bss ≈ 61KB，Hi3861 可用 RAM 约 64KB）。

### 3.2 走过的弯路（全部无效，最终 git 回厂）

1. 任务栈 4096→2048：无效
2. sed 改 `usr_config.mk` 关 IPERF/PWM/FILE_SYSTEM/AT/UART1/DHCPS_GW：**无效——该文件是 Kconfiglib 每次构建从 Kconfig 重新生成的产物**，sed 的修改会被还原（曾误把 `FileSystem mount ok.` 行当固件版本判据，后证实该打印来自 hi_mdm 固有初始化，不受开关控制）
3. 改 `lwipopts.h` 池参数：**无效——lwip 是预编译库（liblwip.a），改头文件不参与编译**
4. 改 `app_main.c` 的 `APP_INIT_VAP_NUM 2→1`：有内存越界风险，回退
5. 产品 json 剔组件脚本有 bug（字典比较写错），误伤面大，git 还原

> **教训：这套 1.0 SDK 不要动 vendor 配置层。所有"减配置"构建的失败点反而更早，方向完全反了。**

### 3.3 决定性手段：双通道标记 + HEX 抓包

1. **分级启动**：`FM_STAGE 1/2/3` 宏控制业务逐层启用 → stage1（按键+状态机）与 stage2（+OLED）稳定，stage3 必挂 → 包围圈收到 stage3 新增内容
2. **printf 标记链**：在每个初始化步骤前后插桩 → 死点随布局漂移，说明是环境性问题
3. **LED 通道**（绕开 printf）：任务入口先闪 5 下 LED —— **发现任务一直活着**，"卡死"是假象
4. **HEX 模式抓串口**（SSCOM 勾选 HEX 显示）——铁证出现：

```
5B 54 52 41 43 45 5D 20 33 20 74 69 6D 65 72 20 6F 6B   = "[TRACE] 3 timer ok"
00 00 00 00 00 00 00 00 00 00 ...                        ← 之后全是 0x00 长流
```

**解码结论：串口输出到 OLED 初始化为止完全正常，随后 TX 线被持续拉低（0x00 帧流）。系统没有崩溃——是串口引脚被抢了。**

### 3.4 根因实锤（官方源码）

`vendor/hisi/hi3861/hi3861/app/wifiiot_app/init/app_io_init.c`：

```c
#ifdef CONFIG_UART0_SUPPORT
    /* uart0 调试串口 */
    hi_io_set_func(HI_IO_NAME_GPIO_3, HI_IO_FUNC_GPIO_3_UART0_TXD); /* uart0 tx */
    hi_io_set_func(HI_IO_NAME_GPIO_4, HI_IO_FUNC_GPIO_4_UART0_RXD); /* uart0 rx */
#endif
```

**GPIO3/GPIO4 = 调试串口 UART0 TX/RX**，而 OLED 驱动把 GPIO3 用作 DC（命令/数据选择）。OLED 一初始化，GPIO3 被复用为 GPIO 且输出锁存默认 0 → UART0 TX 被拉低 → PC 收到 0x00 长流。此前所有"卡死"均为串口假死，系统（屏幕、状态机、采样循环）一直在正常运行。官方功能图上标注的 `UART_RX/UART_TX(IO5/6)` 实为 **UART1（AT 命令口）**，进一步造成误导。

### 3.5 修复

OLED DC → **GPIO14**（左排第 4 孔丝印 IO14），GPIO3/4 永久让给调试串口；RES 脚删除（屏无此针）。修复后首次实现**屏幕与串口同时正常**：

```
[TRACE] 4 oled ok
[SCAN] addr=0x38 ACK ret=0x0
[TRACE] 5 aht20 ok
...
[FM] FocusMate OH stage 3 started
```

## 4. 阶段四：AHT20 三层递进排查（11-20）

接入 AHT20 后 `read failed` 每 2 秒循环。按"电平 → 总线 → 数据"三层排查：

### 4.1 第一层：总线电平探针

失败路径里临时把 GPIO0/1 切回 GPIO 输入（带上拉）读电平，打印后恢复 I²C 复用：

```
[PROBE] SDA=1 SCL=1 (1=high)
```

→ 两线均为高：**供电正常、无短路**（未供电的传感器会钳住总线）。

### 4.2 第二层：总线扫描（借板载 NFC 对照）

AHT20（0x38）与板载 NFC（0x55）共用 I2C1 总线，开机各做一次单字节读：

```
[SCAN] addr=0x38 ACK ret=0x0            ← 传感器在应答！
[SCAN] addr=0x55 no-ack ret=0x80001188  ← 本板未贴 NFC（正常）
```

→ **总线健康、传感器 ACK**，问题收窄到数据层。

### 4.3 第三层：原始字节 + CRC 穷举

打印 7 字节原始帧：

```
[RAW] 18 4f a5 56 a0 a0 75    ← 首字节 0x18：忙位=0、已校准位=1，状态完美
[RAW] 18 4f ce 46 9f be b6    ← 中间字节随捏传感器实时变化 → 真实数据！
[RAW] 18 4f fd f6 9e 68 3c
[RAW] 18 4f be c6 9d 4b 65
[RAW] 18 50 1f 96 9c 13 03
[I2C] crc                      ← 全部被 CRC 校验拒收
```

换算验证：湿度 ≈31.2%（稳定合理），温度 32.7~32.8°C 且随手指加热变化 → **数据是真实有效的，只有 CRC 对不上**。

穷举 CRC 变体（init×poly×位序×字节范围×终异或）对 5 组样本逐一验证，**唯一全中**：

> **本模块 CRC = init 0xFF、poly 0x31、MSB 先行、覆盖 buf[0..5] 共 6 字节（含状态字节）**

而常见资料（含 datasheet 惯例）写的是仅覆盖后 5 字节。一字节之差，全部真实数据被误杀。修复一行参数：

```c
if (Crc8(buf, 6) != buf[6]) { ... }   /* 原为 Crc8(&buf[1], 5) */
```

### 4.4 F1 验收（2026-11-20 17:04）

```
[FM] T=36.0 C H=26.7 %RH
[FM] alarm: T HIGH                 ← 捏传感器越 30°C 上限，边沿触发一次
[FM] T=34.0 C H=30.7 %RH
[FM] T=35.9 C H=74.0 %RH           ← 呼吸靠近，湿度 26→74% 灵敏响应
```

## 5. 调试方法论沉淀（报告"方法"章节素材）

1. **固件版本判据**：用 bin 尺寸 + 固件内特征字符串（如新增日志行）双重确认烧录成功；HiBurn 每次烧录必须重新 Select files，且与串口工具互斥
2. **控制变量烧录**：一次只改一个变量；用宏开关（`FM_STAGE`）实现分级启动，一轮烧录缩小一圈包围圈
3. **双通道诊断**：printf 可能本身是崩溃点时，改用 LED/GPIO 做免 printf 标记；串口与 LED 交叉判定"任务活着但输出坏了"vs"任务没跑"
4. **HEX 抓包**：乱码不能只看形状——0x00 长流=TX 被拉低（引脚被抢），混合乱码=波特率/信号冲突
5. **借板上已知器件对照**：总线扫描同时探测 NFC（0x55），区分"总线坏"vs"单器件坏"
6. **穷举验证假设**：CRC 对不上时，把 init/poly/位序/字节范围/终异或做成参数穷举矩阵，用多组实测样本筛选唯一解
7. **回厂思维**：改动 vendor 配置层前先 `git status` 留痕，走不通立即 `git checkout` 回厂，把问题唯一化到自己的代码
8. **官方源码 > 官方文档**：引脚复用冲突以 `app_io_init.c` 为准，功能图标注（UART_RX/TX=IO5/6）实为 UART1

## 6. 板卡引脚分配终版（BearPi-HM Nano）

| 底板丝印 | GPIO | 用途 |
|---|---|---|
| IIC_SDA（左10）/ IIC_SCL（左9） | GPIO0 / GPIO1 | AHT20（I2C1 @400kHz） |
| GPIO02（左7） | GPIO7 | 蜂鸣器 DFR0032（F4，待接） |
| SPI_SCK（左1） | GPIO10 | OLED CLK（bit-bang） |
| SPI_NSS（左2） | GPIO12 | OLED CS1（与 F2 按键共用，弃用 F2） |
| IO14（左4） | GPIO14 | **OLED DC**（⚠️ 勿用 GPIO3/4） |
| SPI_MOSI（右5） | GPIO9 | OLED MOSI（bit-bang） |
| GPIO04（右1）/ GPIO05（右2） | **GPIO3 / GPIO4** | **UART0 TX/RX（调试串口）——禁作他用** |
| UART_RX / UART_TX（右2/3） | GPIO5 / GPIO6 | UART1（AT 口，未用） |
| — | GPIO2 | 板载 LED（告警/开机自检快闪 5 下） |
| — | GPIO11 | 板载按键 F1 |

固件体积演进：0xB5270（I²C 版 v1）→ 0xB6290（bit-bang 全功能）→ 0x82B90（减配试验期）→ 786,600 B（出厂配置 + 正式版，`b43a4dd02`）。

## 7. 遗留事项

1. ~~F4 蜂鸣器~~ **✅ 已验收（2026-12-10）**：DFR0032 经 PH2.0-3P 转杜邦公线接入（红=VCC、黄=SIG→GPIO7、黑=GND）；因板卡 V3.3/GND 孔不足，屏 + AHT20 + 蜂鸣器统一改走面包板红蓝轨配电；实测计时结束 3 短鸣、T HIGH 越界 1 短鸣、响铃按键静音全部通过。接线期间 OLED 出现乱码，定位为屏线松动（重插恢复），与固件无关
2. ~~第 5 天连续运行~~ **✅ 已验收（2026-12-15）**：三项定向回归（暂停/继续无缝衔接、开机首 60s 越界短鸣、DONE 正体显示）全过，25 分钟自然倒计时全程连续运行无死机；§8 三个修复在此轮实机回归确认闭环
3. 报告素材：本文 §3.4（引脚冲突）与 §4.3（CRC 穷举）为含金量最高的两个案例；§5 方法论可作"调试方法"章节骨架

## 8. AI 辅助代码审查与最终验收（2026-12-15）

外部 AI 对本项目代码审查，报告 3 个 Bug。逐条对照源码人工核验，**3/3 全部属实**，修复后实机回归全过：

| # | Bug（AI 报告） | 人工核验 | 修复 | 回归结果 |
|---|---|---|---|---|
| 1 | 暂停/继续后计时双倍累计（高危） | ✅ 数值代入实锤：暂停用"累计制"、继续用"起点校正制"，两套方案混用，13min+继续 → elapsed 瞬变 26min | 继续时 `s_startTick = now`，统一累计制 | 暂停/继续剩余时间无缝衔接 ✓ |
| 2 | 开机首 60s 越界告警被吞（中危） | ✅ 冷却时间戳初始 0，`(now-0) >= 6000` 首 60s 恒假且边沿被覆盖 | 冷却初始值改为回绕就绪态 `0u - FM_COOL_TICKS` | 开机即捏传感器越界，1 短鸣 ✓ |
| 3 | 字库 W/N 错字形（低危） | ✅ 'W' 实为 X 的点阵（T LOW→"T LOX"）；'N' 斜杠镜像（DONE→"DOИE"） | N={0x7F,0x02,0x04,0x08,0x7F}；W={0x7F,0x60,0x1C,0x60,0x7F} 按点阵规范重绘 | DONE/LOW 正体显示 ✓ |

**两点说明**：① 此前 5 步测试未暴露 Bug1，因 60s 演示时长下暂停只发生在启动数秒内，跳变被淹没——AI 的推演准确；② AI 给出的 Bug3"正确字形"本身有误（缺底部笔画），最终按点阵规范自绘——**AI 审查能发现真问题，但其修复方案仍需人工把关**。

随后进行**全面代码审查**（13 文件全读，对照 F1-F4 验收标准）：全部 PASS；另清理 4 处质量项（sprintf→snprintf ×2、宏名 FM_FOCUS_MIN_DEMO→FM_FOCUS_MIN、死代码 s_sensorErrBeeped/LedSet）。

**第 5 天验收 ✅（同日）**：25 分钟自然倒计时全程连续运行无死机（串口留存）+ 三项定向回归全过。至此 F1–F4 与第 5 天验收全部完成。

## 9. 关键存档

- 代码：`~/project/bearpi-hm_nano/applications/BearPi/BearPi-HM_Nano/sample/focusmate/`（13 文件），commit `b43a4dd02`
- 本地备份：`C:\Users\Administrator\Desktop\FocusMate_code\` + `FocusMate_code.tar.gz`
- 交接文档：`FocusMate_OH_开发交接文档.md`（§11 冲刺表已更新验收状态）

#include <stdint.h>
#include <unistd.h>
#include "wifiiot_gpio.h"
#include "wifiiot_gpio_ex.h"
#include "fm_ssd1306.h"

/* SPI 软件模拟（bit-bang）：SDK 1.0 的硬件 SPI 底层未实现，用 4 根 GPIO 翻转产生时序。
 * 接线（对应底板丝印）：CLK->SPI_SCK针(GPIO10) MOSI->SPI_MOSI针(GPIO9)
 * CS1->SPI_NSS针(GPIO12) DC->IO14针(GPIO14)
 * ⚠️ GPIO3/GPIO4 = 调试串口 UART0 TX/RX（vendor app_io_init.c 官方实锤），
 *    OLED 严禁占用；此前 DC 用 GPIO3 导致串口假死（0x00 流），已修正 */
#define PIN_SPI_CK   WIFI_IOT_IO_NAME_GPIO_10
#define PIN_SPI_MOSI WIFI_IOT_IO_NAME_GPIO_9
#define PIN_CS       WIFI_IOT_IO_NAME_GPIO_12
#define PIN_DC       WIFI_IOT_IO_NAME_GPIO_14

static void PinHigh(WifiIotGpioIdx id)
{
    GpioSetOutputVal(id, 1u);
}

static void PinLow(WifiIotGpioIdx id)
{
    GpioSetOutputVal(id, 0u);
}

/* ---------- GPIO 初始化（全部输出） ---------- */

static void OLED_BusInit(void)
{
    IoSetFunc(PIN_SPI_CK, WIFI_IOT_IO_FUNC_GPIO_10_GPIO);
    IoSetFunc(PIN_SPI_MOSI, WIFI_IOT_IO_FUNC_GPIO_9_GPIO);
    IoSetFunc(PIN_CS, WIFI_IOT_IO_FUNC_GPIO_12_GPIO);
    IoSetFunc(PIN_DC, WIFI_IOT_IO_FUNC_GPIO_14_GPIO);

    GpioSetDir(PIN_SPI_CK, WIFI_IOT_GPIO_DIR_OUT);
    GpioSetDir(PIN_SPI_MOSI, WIFI_IOT_GPIO_DIR_OUT);
    GpioSetDir(PIN_CS, WIFI_IOT_GPIO_DIR_OUT);
    GpioSetDir(PIN_DC, WIFI_IOT_GPIO_DIR_OUT);

    PinLow(PIN_SPI_CK);                /* SPI Mode 0：时钟空闲低 */
    PinLow(PIN_SPI_MOSI);
    PinHigh(PIN_CS);                   /* 片选空闲拉高 */
}

/* 屏无 RES 针（未接线），上电自复位，仅等上电稳定 */
static void OLED_HwReset(void)
{
    usleep(120000);
}

/* 软件 SPI：MSB 先发，时钟上升沿采样（SPI Mode 0） */
static void SpiWriteByte(uint8_t b)
{
    for (uint8_t i = 0; i < 8; i++) {
        if (b & 0x80u) {
            PinHigh(PIN_SPI_MOSI);
        } else {
            PinLow(PIN_SPI_MOSI);
        }
        PinHigh(PIN_SPI_CK);           /* 上升沿：SSD1306 锁存该位 */
        PinLow(PIN_SPI_CK);
        b = (uint8_t)(b << 1);
    }
}

/* ---------- 底层：写命令 / 写数据 ---------- */

static void OLED_WriteCmd(uint8_t cmd)
{
    PinLow(PIN_DC);                    /* DC=0：命令 */
    PinLow(PIN_CS);
    SpiWriteByte(cmd);
    PinHigh(PIN_CS);
}

static void OLED_WriteData(const uint8_t *payload, uint16_t len)
{
    PinHigh(PIN_DC);                   /* DC=1：显示数据 */
    PinLow(PIN_CS);
    while (len--) {
        SpiWriteByte(*payload++);
    }
    PinHigh(PIN_CS);
}

/* ---------- 精简 ASCII 字库（5x8 点阵，每字符 5 字节）----------
 * 只收录本项目需要的字符；某字符形状如有偏差不影响验收，后续可换完整字库 */
typedef struct { char ch; uint8_t d[5]; } FontItem;

static const FontItem FONT_TABLE[] = {
    {' ', {0x00,0x00,0x00,0x00,0x00}}, {'!', {0x00,0x00,0x5F,0x00,0x00}},
    {'.', {0x00,0x60,0x60,0x00,0x00}}, {':', {0x00,0x36,0x36,0x00,0x00}},
    {'%', {0x23,0x13,0x08,0x64,0x62}},
    {'0', {0x3E,0x51,0x49,0x45,0x3E}}, {'1', {0x00,0x42,0x7F,0x40,0x00}},
    {'2', {0x42,0x61,0x51,0x49,0x46}}, {'3', {0x21,0x41,0x45,0x4B,0x31}},
    {'4', {0x18,0x14,0x12,0x7F,0x10}}, {'5', {0x27,0x45,0x45,0x45,0x39}},
    {'6', {0x3C,0x4A,0x49,0x49,0x30}}, {'7', {0x01,0x71,0x09,0x05,0x03}},
    {'8', {0x36,0x49,0x49,0x49,0x36}}, {'9', {0x06,0x49,0x49,0x29,0x1E}},
    {'A', {0x7E,0x11,0x11,0x11,0x7E}}, {'C', {0x3E,0x41,0x41,0x41,0x22}},
    {'D', {0x7F,0x41,0x41,0x22,0x1E}}, {'E', {0x7F,0x49,0x49,0x49,0x41}},
    {'F', {0x7F,0x09,0x09,0x09,0x01}}, {'G', {0x3E,0x41,0x49,0x49,0x7A}},
    {'H', {0x7F,0x08,0x08,0x08,0x7F}}, {'I', {0x00,0x41,0x7F,0x41,0x00}},
    {'K', {0x7F,0x08,0x14,0x22,0x41}}, {'L', {0x7F,0x40,0x40,0x40,0x40}},
    {'M', {0x7F,0x02,0x0C,0x02,0x7F}}, {'N', {0x7F,0x08,0x04,0x02,0x7F}},
    {'O', {0x3E,0x41,0x41,0x41,0x3E}}, {'P', {0x7F,0x09,0x09,0x09,0x06}},
    {'R', {0x7F,0x09,0x19,0x29,0x46}}, {'S', {0x46,0x49,0x49,0x49,0x31}},
    {'T', {0x01,0x01,0x7F,0x01,0x01}}, {'U', {0x3F,0x40,0x40,0x40,0x3F}},
    {'W', {0x63,0x14,0x08,0x14,0x63}},
};

static const uint8_t *Font_Lookup(char c)
{
    for (uint32_t i = 0; i < sizeof(FONT_TABLE) / sizeof(FONT_TABLE[0]); i++) {
        if (FONT_TABLE[i].ch == c) return FONT_TABLE[i].d;
    }
    return FONT_TABLE[0].d;            /* 查不到当空格显示 */
}

/* ---------- 中层：定位 ---------- */

/* 页寻址模式：page 0~7（每页 8 像素高），x 0~127（列） */
static void OLED_SetPos(uint8_t x, uint8_t page)
{
    OLED_WriteCmd(0xB0 | page);        /* 设置页地址 */
    OLED_WriteCmd(0x00 | (x & 0x0F));  /* 列地址低 4 位 */
    OLED_WriteCmd(0x10 | (x >> 4));    /* 列地址高 4 位 */
}

void SSD1306_Init(void)
{
    OLED_BusInit();
    OLED_HwReset();                    /* 屏无 RES 针时此操作无害 */

    /* SSD1306 初始化命令序列（页寻址模式），0x8D 0x14 开电荷泵必须 */
    static const uint8_t cmds[] = {
        0xAE,       /* 关显示 */
        0x20, 0x02, /* 页寻址模式 */
        0xC8,       /* COM 扫描方向：从下到上 */
        0x40,       /* 起始行 0 */
        0x81, 0xCF, /* 对比度 */
        0xA1,       /* 段重映射：左右方向 */
        0xA6,       /* 正常显示（非反色） */
        0xA8, 0x3F, /* 复用率 1/64 */
        0xD3, 0x00, /* 显示偏移 0 */
        0xD5, 0x80, /* 时钟频率 */
        0xD9, 0xF1, /* 充电周期 */
        0xDA, 0x12, /* COM 引脚配置 */
        0xDB, 0x40, /* VCOMH 电压 */
        0x8D, 0x14, /* 开启电荷泵（没有它屏幕全黑！） */
        0xAF,       /* 开显示 */
    };
    for (uint32_t i = 0; i < sizeof(cmds); i++) OLED_WriteCmd(cmds[i]);
}

/* ---------- 上层：全屏填充 / 显示字符串 ---------- */

void SSD1306_Fill(uint8_t fill)
{
    for (uint8_t page = 0; page < 8; page++) {
        OLED_SetPos(0, page);
        uint8_t row[16];
        for (uint8_t i = 0; i < 16; i++) row[i] = fill;
        for (uint8_t b = 0; b < 8; b++) OLED_WriteData(row, 16);  /* 16*8=128 列 */
    }
}

void SSD1306_ShowString(uint8_t x, uint8_t page, const char *str)
{
    while (*str) {
        const uint8_t *g = Font_Lookup(*str);
        OLED_SetPos(x, page);
        uint8_t buf[6] = {g[0], g[1], g[2], g[3], g[4], 0x00};    /* 第 6 列留白 */
        OLED_WriteData(buf, 6);
        x += 6;
        if (x > 122) break;            /* 超出屏宽就停，防止越界 */
        str++;
    }
}

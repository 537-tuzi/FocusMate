#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include "wifiiot_i2c.h"
#include "hi_io.h"
#include "fm_aht20.h"

/* AHT20 通信协议要点见交接文档 §8.2 */
#define AHT20_ADDR8    (0x38 << 1)     /* 7 位地址 0x38 -> 8 位 0x70 */
#define AHT20_I2C_IDX  WIFI_IOT_I2C_IDX_1
#define AHT20_FAIL_LIMIT 3u            /* 连续失败 N 次触发软复位恢复 */

/* 演示模式开关：1 = 无 AHT20 时生成模拟温湿度（验证告警链路/现场演示）；
 * 0 = 走真实 AHT20 传感器（真机验收用） */
#define FM_SENSOR_DEMO 0

static uint8_t s_failCnt = 0;

/* CRC8：多项式 0x31，初始值 0xFF；实测本模块 CRC 覆盖状态+湿度+温度共 6 字节
 * （部分资料写仅 5 字节，与实机不符，以此为准） */
static uint8_t Crc8(const uint8_t *d, uint32_t n)
{
    uint8_t crc = 0xFF;
    while (n--) {
        crc ^= *d++;
        for (uint8_t i = 0; i < 8; i++) {
            crc = (crc & 0x80u) ? (uint8_t)((uint8_t)(crc << 1) ^ 0x31u) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

/* 引脚复用：IO00=I2C1_SDA，IO01=I2C1_SCL（交接文档 §7.2） */
static void AHT20_I2cPinsInit(void)
{
    hi_io_set_func(HI_IO_NAME_GPIO_0, HI_IO_FUNC_GPIO_0_I2C1_SDA);
    hi_io_set_func(HI_IO_NAME_GPIO_1, HI_IO_FUNC_GPIO_1_I2C1_SCL);
    (void)I2cInit(AHT20_I2C_IDX, 400000u);          /* 400kHz */
}

static uint8_t AHT20_ReadStatus(void)
{
    uint8_t st = 0;
    WifiIotI2cData data = {.receiveBuf = &st, .receiveLen = 1};
    (void)I2cRead(AHT20_I2C_IDX, AHT20_ADDR8, &data);
    return st;
}

static void AHT20_Trigger(void)
{
    uint8_t cmd[3] = {0xAC, 0x33, 0x00};
    WifiIotI2cData data = {.sendBuf = cmd, .sendLen = 3};
    hi_u32 ret = I2cWrite(AHT20_I2C_IDX, AHT20_ADDR8, &data);
    if (ret != 0) {
        printf("[I2C] %s ret=0x%x\r\n", "trig err", (unsigned)ret);
    }
}

/* 软复位 0xBA：传感器异常后的恢复尝试（随后需重等校准位） */
static void AHT20_SoftReset(void)
{
    uint8_t cmd = 0xBA;
    WifiIotI2cData data = {.sendBuf = &cmd, .sendLen = 1};
    (void)I2cWrite(AHT20_I2C_IDX, AHT20_ADDR8, &data);
    usleep(20000);
    if ((AHT20_ReadStatus() & 0x08u) == 0) {        /* 校准位丢失则重新初始化 */
        uint8_t initCmd[3] = {0xBE, 0x08, 0x00};
        WifiIotI2cData init = {.sendBuf = initCmd, .sendLen = 3};
        (void)I2cWrite(AHT20_I2C_IDX, AHT20_ADDR8, &init);
        usleep(10000);
    }
}

/* 总线扫描：0x38=AHT20，0x55=板载 NFC（与本传感器共用 I2C1 总线）。
 * 谁应答一目了然：NFC 应答=总线好、传感器问题；都不应答=总线层问题 */
static void AHT20_BusScan(void)
{
    const unsigned char addrs[2] = {0x38, 0x55};
    for (unsigned i = 0; i < 2; i++) {
        uint8_t b = 0;
        WifiIotI2cData d = {.receiveBuf = &b, .receiveLen = 1};
        unsigned ret = I2cRead(AHT20_I2C_IDX, (addrs[i] << 1), &d);
        printf("[SCAN] %s=0x%02x %s ret=0x%x\r\n", "addr", (unsigned)addrs[i],
               (ret == 0) ? "ACK" : "no-ack", ret);
        usleep(5000);
    }
}

void AHT20_Init(void)
{
    AHT20_I2cPinsInit();
    usleep(40000);                                  /* 上电等 40ms */
    if ((AHT20_ReadStatus() & 0x08u) == 0) {        /* bit3=1 表示已校准 */
        uint8_t initCmd[3] = {0xBE, 0x08, 0x00};
        WifiIotI2cData data = {.sendBuf = initCmd, .sendLen = 3};
        (void)I2cWrite(AHT20_I2C_IDX, AHT20_ADDR8, &data);
        usleep(10000);
    }
    AHT20_BusScan();                                /* 开机总线自检（打印一次） */
}

uint8_t AHT20_Read(FmEnvData *out)
{
    if (out == NULL) {
        return 0;
    }
    out->ok = 0;

#if FM_SENSOR_DEMO
    /* 模拟曲线（采样间隔 2s）：温度 20→33.3→20 三角波（约 30s 越上限触发 T HIGH），
     * 湿度 45→85 锯齿（约 52s 越上限触发 H HIGH），周期 80s 循环 */
    static uint32_t s_step = 0;
    uint32_t phase = s_step % 40u;
    s_step++;
    if (phase < 20u) {
        out->tempC = 20.0f + (float)phase * 0.7f;
    } else {
        out->tempC = 33.3f - (float)(phase - 20u) * 0.7f;
    }
    out->humi = 45.0f + (float)phase * 1.0f;
    out->ok = 1;
    return 1;
#else

    uint8_t buf[7] = {0};
    WifiIotI2cData rd = {.receiveBuf = buf, .receiveLen = 7};

    AHT20_Trigger();
    usleep(80000);                                  /* 测量约需 80ms */
    hi_u32 ret = I2cRead(AHT20_I2C_IDX, AHT20_ADDR8, &rd);
    if (ret != 0) {
        printf("[I2C] %s ret=0x%x\r\n", "read err", (unsigned)ret);
        goto fail;
    }
    if ((buf[0] & 0x80u) != 0) {                    /* 忙位未清零 */
        printf("[I2C] %s\r\n", "busy");
        goto fail;
    }
    if (Crc8(buf, 6) != buf[6]) {                   /* CRC 覆盖 buf[0..5] 共 6 字节（实测） */
        printf("[I2C] %s\r\n", "crc");
        goto fail;
    }

    /* 7 字节：状态 + 湿度 20bit + 温度 20bit + CRC（§8.2 换算公式） */
    uint32_t humiRaw = ((uint32_t)buf[1] << 12) | ((uint32_t)buf[2] << 4) | (buf[3] >> 4);
    uint32_t tempRaw = (((uint32_t)buf[3] & 0x0Fu) << 16) | ((uint32_t)buf[4] << 8) | buf[5];
    out->humi    = (float)humiRaw * 100.0f / 1048576.0f;
    out->tempC   = (float)tempRaw * 200.0f / 1048576.0f - 50.0f;
    out->ok      = 1;
    s_failCnt    = 0;
    return 1;

fail:
    s_failCnt++;
    if (s_failCnt >= AHT20_FAIL_LIMIT) {            /* 连续失败：尝试自愈 */
        AHT20_SoftReset();
        s_failCnt = 0;
    }
    return 0;
#endif /* FM_SENSOR_DEMO */
}

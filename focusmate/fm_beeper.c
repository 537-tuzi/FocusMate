#include <stdint.h>
#include "cmsis_os2.h"
#include "wifiiot_gpio.h"
#include "wifiiot_gpio_ex.h"
#include "fm_beeper.h"

#define BEEP_GPIO      WIFI_IOT_IO_NAME_GPIO_7
#define BEEP_ON_LEVEL  1      /* 高电平触发；若实机为低电平触发模块，改 0 */
#define BEEP_OFF_LEVEL 0
#define BEEP_MS_TICKS  20     /* 鸣/停各 200ms（tick=10ms） */

static uint8_t  s_seq = 0;         /* 剩余鸣叫次数 */
static uint8_t  s_on = 0;          /* 当前电平状态 */
static uint32_t s_toggleTick = 0;  /* 下次电平翻转时刻 */
static uint8_t  s_muted = 0;

void Beeper_Init(void)
{
    IoSetFunc(BEEP_GPIO, WIFI_IOT_IO_FUNC_GPIO_7_GPIO);
    GpioSetDir(BEEP_GPIO, WIFI_IOT_GPIO_DIR_OUT);
    GpioSetOutputVal(BEEP_GPIO, BEEP_OFF_LEVEL);
}

void Beeper_StartSeq(uint8_t count)
{
    s_seq = count;
    s_on = 0;
    s_toggleTick = 0;              /* 立即开始第一声 */
    s_muted = 0;
}

void Beeper_Mute(void)
{
    if (s_seq > 0) {
        s_muted = 1;
        s_seq = 0;                 /* 当前序列作废，下一个新序列自动解除静音 */
    }
}

void Beeper_Tick(void)
{
    uint32_t now = osKernelGetTickCount();

    if (s_seq == 0) {
        if (s_on) {
            GpioSetOutputVal(BEEP_GPIO, BEEP_OFF_LEVEL);
            s_on = 0;
        }
        return;
    }
    if (s_toggleTick != 0 && now < s_toggleTick) {
        return;                    /* 未到翻转时刻 */
    }
    if (s_on) {
        GpioSetOutputVal(BEEP_GPIO, BEEP_OFF_LEVEL);
        s_on = 0;
        s_seq--;
        s_toggleTick = now + BEEP_MS_TICKS;
    } else {
        GpioSetOutputVal(BEEP_GPIO, BEEP_ON_LEVEL);
        s_on = 1;
        s_toggleTick = now + BEEP_MS_TICKS;
    }
}

#include <stdint.h>
#include "cmsis_os2.h"
#include "wifiiot_gpio.h"
#include "wifiiot_gpio_ex.h"
#include "fm_button.h"

/* 板载用户按键 F1 = GPIO11，内部上拉，按下为低电平（官方 B2 例程同款配置） */
#define BTN_GPIO        WIFI_IOT_IO_NAME_GPIO_11
#define BTN_LONG_TICKS  100        /* 1s（tick=10ms），超过判长按 */

static uint8_t  s_stable = 1;      /* 稳定电平：1=释放 0=按下 */
static uint8_t  s_lastRaw = 1;     /* 上次原始电平 */
static uint32_t s_pressTick = 0;   /* 按下时刻（tick） */

void Button_Init(void)
{
    IoSetFunc(BTN_GPIO, WIFI_IOT_IO_FUNC_GPIO_11_GPIO);
    GpioSetDir(BTN_GPIO, WIFI_IOT_GPIO_DIR_IN);
    IoSetPull(BTN_GPIO, WIFI_IOT_IO_PULL_UP);
}

/* 去抖：连续两次采样一致才确认翻转（20ms 周期 x2 = 40ms 确认） */
ButtonEvent Button_Scan(void)
{
    WifiIotGpioValue v = WIFI_IOT_GPIO_VALUE1;
    GpioGetInputVal(BTN_GPIO, &v);
    uint8_t raw = (v == WIFI_IOT_GPIO_VALUE0) ? 0u : 1u;

    if (raw != s_lastRaw) {        /* 电平刚跳变，先观察 */
        s_lastRaw = raw;
        return BTN_EVT_NONE;
    }
    if (raw == s_stable) {         /* 与稳定值一致，无事件 */
        return BTN_EVT_NONE;
    }

    s_stable = raw;                /* 确认翻转 */
    uint32_t now = osKernelGetTickCount();
    if (raw == 0) {                /* 按下：记录起点 */
        s_pressTick = now;
        return BTN_EVT_NONE;
    }
    /* 释放：按时长判定短/长按 */
    return ((now - s_pressTick) >= BTN_LONG_TICKS) ? BTN_EVT_LONG : BTN_EVT_SHORT;
}

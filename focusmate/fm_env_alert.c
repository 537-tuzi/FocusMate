#include <stdint.h>
#include "cmsis_os2.h"
#include "wifiiot_gpio.h"
#include "wifiiot_gpio_ex.h"
#include "fm_env_alert.h"
#include "fm_beeper.h"

/* 阈值为演示参数（交接文档 §5），非医疗/健康判断 */
#define FM_T_LOW   18.0f
#define FM_T_HIGH  30.0f
#define FM_H_LOW   30.0f
#define FM_H_HIGH  70.0f
#define FM_COOL_TICKS 6000u   /* 同类告警冷却 60s（tick=10ms） */

#define LED_GPIO   WIFI_IOT_IO_NAME_GPIO_2

static AlarmType s_prev = ALARM_NONE;      /* 上一轮告警，用于边沿判定 */
static uint32_t  s_lastBeepTick = 0u - FM_COOL_TICKS;  /* 冷却初始即就绪：开机首 60s 内越界照常短鸣（无符号回绕） */
static uint8_t   s_sensorErrBeeped = 0;    /* 异常提示只播报一次 */

void EnvAlert_Init(void)
{
    IoSetFunc(LED_GPIO, WIFI_IOT_IO_FUNC_GPIO_2_GPIO);
    GpioSetDir(LED_GPIO, WIFI_IOT_GPIO_DIR_OUT);
    GpioSetOutputVal(LED_GPIO, 0);
    Beeper_Init();
}

/* 阈值分类：按温度优先级返回单一告警 */
static AlarmType Classify(float tempC, float humi)
{
    if (tempC > FM_T_HIGH) return ALARM_T_HIGH;
    if (tempC < FM_T_LOW)  return ALARM_T_LOW;
    if (humi  > FM_H_HIGH) return ALARM_H_HIGH;
    if (humi  < FM_H_LOW)  return ALARM_H_LOW;
    return ALARM_NONE;
}

AlarmType EnvAlert_Check(const FmEnvData *env)
{
    AlarmType cur;
    uint32_t now = osKernelGetTickCount();

    if (env == NULL || !env->ok) {
        cur = ALARM_SENSOR_ERR;            /* 异常：亮灯显示，不蜂鸣（F1 验收） */
        if (!s_sensorErrBeeped) {
            s_sensorErrBeeped = 1;
        }
    } else {
        s_sensorErrBeeped = 0;
        cur = Classify(env->tempC, env->humi);
        uint8_t edge = (s_prev == ALARM_NONE || cur != s_prev);
        if (cur != ALARM_NONE && edge && (now - s_lastBeepTick) >= FM_COOL_TICKS) {
            Beeper_StartSeq(1);            /* 越界边沿：短鸣一次 */
            s_lastBeepTick = now;
        }
    }
    s_prev = cur;
    return cur;
}

void EnvAlert_OnKey(void)
{
    Beeper_Mute();                         /* 响铃时任意按键确认/静音 */
}

void EnvAlert_BeepDone(void)
{
    Beeper_StartSeq(3);                    /* 完成提醒：3 短鸣，只触发一次 */
}

void EnvAlert_LedSet(uint8_t on)
{
    GpioSetOutputVal(LED_GPIO, on ? 1u : 0u);
}

/* 定宽文本：保证 UI 整行覆盖，无残留 */
const char *EnvAlert_Name(AlarmType a)
{
    switch (a) {
    case ALARM_T_HIGH:     return "T HIGH   ";
    case ALARM_T_LOW:      return "T LOW    ";
    case ALARM_H_HIGH:     return "H HIGH   ";
    case ALARM_H_LOW:      return "H LOW    ";
    case ALARM_SENSOR_ERR: return "SENSOR ERR";
    default:               return "OK";
    }
}

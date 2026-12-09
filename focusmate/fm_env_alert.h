#ifndef FM_ENV_ALERT_H
#define FM_ENV_ALERT_H

#include <stdint.h>
#include "fm_shared.h"

typedef enum {
    ALARM_NONE = 0,
    ALARM_T_HIGH,        /* 温度偏高 */
    ALARM_T_LOW,         /* 温度偏低 */
    ALARM_H_HIGH,        /* 湿度偏高 */
    ALARM_H_LOW,         /* 湿度偏低 */
    ALARM_SENSOR_ERR,    /* 传感器异常 */
} AlarmType;

/* 阈值告警：边沿触发一次蜂鸣 + 60s 冷却节流；传感器异常只显示不鸣叫 */
void        EnvAlert_Init(void);    /* LED GPIO2 初始化（蜂鸣器由 fm_beeper 负责） */
AlarmType   EnvAlert_Check(const FmEnvData *env);
void        EnvAlert_OnKey(void);   /* 任意按键：确认/静音当前蜂鸣 */
void        EnvAlert_BeepDone(void);/* 计时完成提醒：短鸣 3 次 */
void        EnvAlert_LedSet(uint8_t on);
const char *EnvAlert_Name(AlarmType a);   /* 返回定宽文本，UI 直接整行覆盖 */

#endif

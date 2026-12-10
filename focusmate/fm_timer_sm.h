#ifndef FM_TIMER_SM_H
#define FM_TIMER_SM_H

#include <stdint.h>
#include "fm_button.h"

typedef enum {
    FM_IDLE = 0,    /* 空闲 */
    FM_FOCUS,       /* 专注倒计时中 */
    FM_PAUSE,       /* 暂停 */
    FM_DONE,        /* 完成 */
} FmState;

/* 演示时长 1 分钟（第 5 天连续运行测试改回 25：FM_FOCUS_MIN 25） */
#define FM_FOCUS_MIN_DEMO 25

void     TimerSM_Init(void);
void     TimerSM_OnButton(ButtonEvent evt);  /* 按键事件驱动状态转换 */
uint8_t  TimerSM_Tick(void);                 /* 主循环调用；返回 1=刚进入 DONE（只一次） */
FmState  TimerSM_GetState(void);
uint32_t TimerSM_GetRemainSec(void);         /* 剩余秒数，用于 MM:SS 显示 */
const char *TimerSM_StateName(FmState s);    /* 状态名文本（串口日志用） */

#endif

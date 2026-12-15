#include <stdint.h>
#include "cmsis_os2.h"
#include "fm_timer_sm.h"

/* LiteOS 默认 100Hz tick（10ms/节拍）；计时全程用 tick 差值，不受循环延迟影响 */
#define FM_TICK_PER_SEC 100u
#define FM_TOTAL_TICKS  ((uint32_t)FM_FOCUS_MIN_DEMO * 60u * FM_TICK_PER_SEC)

static FmState  s_state = FM_IDLE;
static uint32_t s_startTick = 0;     /* 本段专注的起始 tick */
static uint32_t s_elapsedTicks = 0;  /* 暂停时已累计的 tick 数 */

void TimerSM_Init(void)
{
    s_state = FM_IDLE;
    s_elapsedTicks = 0;
}

/* 状态转换表（交接文档 §8.4）：短按推进 IDLE->FOCUS<->PAUSE->DONE，长按任意状态回 IDLE */
void TimerSM_OnButton(ButtonEvent evt)
{
    uint32_t now = osKernelGetTickCount();
    switch (s_state) {
    case FM_IDLE:
        if (evt == BTN_EVT_SHORT) {
            s_startTick = now;
            s_elapsedTicks = 0;
            s_state = FM_FOCUS;
        }
        break;
    case FM_FOCUS:
        if (evt == BTN_EVT_SHORT) {
            s_elapsedTicks += now - s_startTick;   /* 记录已累计 */
            s_state = FM_PAUSE;
        } else {                                    /* 长按重置 */
            s_state = FM_IDLE;
            s_elapsedTicks = 0;
        }
        break;
    case FM_PAUSE:
        if (evt == BTN_EVT_SHORT) {
            s_startTick = now;                     /* 本段重新起表，s_elapsedTicks 保留累计（勿校正起点，否则双倍计数） */
            s_state = FM_FOCUS;
        } else {
            s_state = FM_IDLE;
            s_elapsedTicks = 0;
        }
        break;
    case FM_DONE:
    default:                                        /* 短按/长按都回 IDLE */
        s_state = FM_IDLE;
        s_elapsedTicks = 0;
        break;
    }
}

/* 检查倒计时是否到 0；到 0 转 DONE 并返回 1（只触发一次） */
uint8_t TimerSM_Tick(void)
{
    if (s_state != FM_FOCUS) {
        return 0;
    }
    uint32_t elapsed = s_elapsedTicks + (osKernelGetTickCount() - s_startTick);
    if (elapsed >= FM_TOTAL_TICKS) {
        s_state = FM_DONE;
        return 1;
    }
    return 0;
}

FmState TimerSM_GetState(void)
{
    return s_state;
}

const char *TimerSM_StateName(FmState s)
{
    switch (s) {
    case FM_IDLE:  return "IDLE";
    case FM_FOCUS: return "FOCUS";
    case FM_PAUSE: return "PAUSE";
    case FM_DONE:  return "DONE";
    default:       return "?";
    }
}

uint32_t TimerSM_GetRemainSec(void)
{
    if (s_state == FM_IDLE) {
        return FM_TOTAL_TICKS / FM_TICK_PER_SEC;
    }
    if (s_state == FM_DONE) {
        return 0;
    }
    uint32_t elapsed = s_elapsedTicks;
    if (s_state == FM_FOCUS) {
        elapsed += osKernelGetTickCount() - s_startTick;
    }
    uint32_t remainTicks = (elapsed >= FM_TOTAL_TICKS) ? 0u : (FM_TOTAL_TICKS - elapsed);
    return remainTicks / FM_TICK_PER_SEC;
}

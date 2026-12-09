#ifndef FM_BEEPER_H
#define FM_BEEPER_H

#include <stdint.h>

/* 有源蜂鸣器非阻塞驱动：鸣 200ms 间隔 200ms 的序列，由主循环 Tick 推进 */
void Beeper_Init(void);                 /* GPIO 初始化并保持静默 */
void Beeper_StartSeq(uint8_t count);    /* 启动 N 次鸣叫序列 */
void Beeper_Mute(void);                 /* 静音当前正在进行的序列 */
void Beeper_Tick(void);                 /* 主循环每 20ms 调用 */

#endif

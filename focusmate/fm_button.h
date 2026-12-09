#ifndef FM_BUTTON_H
#define FM_BUTTON_H

#include <stdint.h>

typedef enum {
    BTN_EVT_NONE = 0,
    BTN_EVT_SHORT,      /* 短按（按下后 1s 内释放） */
    BTN_EVT_LONG,       /* 长按（按下持续超 1s） */
} ButtonEvent;

void Button_Init(void);
ButtonEvent Button_Scan(void);   /* 主循环每 20ms 调一次，返回本次事件 */

#endif

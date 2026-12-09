#ifndef FM_OLED_UI_H
#define FM_OLED_UI_H

#include "fm_shared.h"
#include "fm_timer_sm.h"
#include "fm_env_alert.h"

/* UI 快照：主循环每轮填充后交给渲染层 */
typedef struct {
    FmState          state;
    uint32_t         remainSec;
    const FmEnvData *env;      /* NULL 或 ok=0 视为传感器异常 */
    AlarmType        alarm;
} FmUiModel;

void OledUI_Init(void);
void OledUI_Render(const FmUiModel *m);   /* 脏检查：内容未变的行不写 I2C */

#endif

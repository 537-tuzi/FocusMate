#include <stdio.h>
#include <string.h>
#include "fm_oled_ui.h"
#include "fm_ssd1306.h"

/* 页面布局（交接文档 §8.3）：四行，行号即 OLED 页地址 */
#define UI_PAGE_STATE  0u
#define UI_PAGE_TIMER  2u
#define UI_PAGE_ENV    4u
#define UI_PAGE_ALARM  6u
#define UI_LINE_MAX    18u     /* 每行定宽 18 字符（18*6=108 像素），补空格覆盖残留 */

static char s_cache[4][UI_LINE_MAX];   /* 上次渲染内容，用于脏检查 */
static uint8_t s_inited = 0;

void OledUI_Init(void)
{
    SSD1306_Init();
    SSD1306_Fill(0x00);
    for (uint8_t i = 0; i < 4; i++) {
        s_cache[i][0] = '\0';
    }
    s_inited = 1;
}

static const char *StateText(FmState s)
{
    switch (s) {
    case FM_IDLE:  return "IDLE";
    case FM_FOCUS: return "FOCUS";
    case FM_PAUSE: return "PAUSE";
    case FM_DONE:  return "DONE";
    default:       return "?";
    }
}

/* 定宽绘制 + 脏检查：文本未变化时跳过 I2C 事务，大幅减少总线占用 */
static void DrawLine(uint8_t page, uint8_t idx, const char *text)
{
    char line[UI_LINE_MAX];
    uint8_t i = 0;
    while (text[i] != '\0' && i < UI_LINE_MAX - 1u) {
        line[i] = text[i];
        i++;
    }
    while (i < UI_LINE_MAX - 1u) {
        line[i++] = ' ';               /* 右侧补空格，覆盖切换前的旧字符 */
    }
    line[i] = '\0';

    if (strncmp(s_cache[idx], line, UI_LINE_MAX) == 0) {
        return;                        /* 无变化，不刷 */
    }
    memcpy(s_cache[idx], line, UI_LINE_MAX);
    SSD1306_ShowString(0, page, line);
}

void OledUI_Render(const FmUiModel *m)
{
    if (m == NULL || !s_inited) {
        return;
    }
    char buf[UI_LINE_MAX];

    DrawLine(UI_PAGE_STATE, 0, StateText(m->state));

    (void)snprintf(buf, sizeof(buf), "%02u:%02u", m->remainSec / 60u, m->remainSec % 60u);
    DrawLine(UI_PAGE_TIMER, 1, buf);

    if (m->env != NULL && m->env->ok) {
        int t10 = (int)(m->env->tempC * 10.0f + 0.5f);
        int h1  = (int)(m->env->humi + 0.5f);
        (void)snprintf(buf, sizeof(buf), "T:%d.%dC H:%d%%", t10 / 10, t10 % 10, h1);
    } else {
        (void)strcpy(buf, "SENSOR ERR");
    }
    DrawLine(UI_PAGE_ENV, 2, buf);

    DrawLine(UI_PAGE_ALARM, 3, EnvAlert_Name(m->alarm));
}

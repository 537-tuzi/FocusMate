#include <unistd.h>
#include <stdint.h>
#include "ohos_init.h"
#include "cmsis_os2.h"
#include "wifiiot_gpio.h"
#include "wifiiot_gpio_ex.h"
#include "fm_log.h"
#include "fm_shared.h"
#include "fm_aht20.h"
#include "fm_oled_ui.h"
#include "fm_button.h"
#include "fm_timer_sm.h"
#include "fm_env_alert.h"
#include "fm_beeper.h"

/* 启用层级开关（排障时可降级启动）：
 * 1 = 按键 + 状态机  2 = + OLED（bit-bang SPI）  3 = 全功能（当前） */
#define FM_STAGE 3

/* 单循环架构（交接文档 §8.6）：20ms 主周期，全模块非阻塞 */
#define FM_LOOP_MS        20u    /* 主循环周期 */
#define FM_SAMPLE_EVERY   100u   /* 100 轮 = 2s 采样一次 */
#define FM_UI_EVERY       5u     /* 5 轮 = 100ms 渲染一次（内部脏检查兜底） */

__attribute__((unused)) static void LedSet(uint8_t on)
{
    GpioSetOutputVal(WIFI_IOT_IO_NAME_GPIO_2, on ? 1u : 0u);   /* 板载 LED：告警/异常亮 */
}

static void *FocusMateTask(const char *arg)
{
    (void)arg;
    /* 开机自检：LED 快闪 5 下 = 固件存活标志（blink 自检保留为特性） */
    GpioInit();
    IoSetFunc(WIFI_IOT_IO_NAME_GPIO_2, WIFI_IOT_IO_FUNC_GPIO_2_GPIO);
    GpioSetDir(WIFI_IOT_IO_NAME_GPIO_2, WIFI_IOT_GPIO_DIR_OUT);
    for (uint8_t i = 0; i < 5u; i++) {
        GpioSetOutputVal(WIFI_IOT_IO_NAME_GPIO_2, 1);
        usleep(200000);
        GpioSetOutputVal(WIFI_IOT_IO_NAME_GPIO_2, 0);
        usleep(200000);
    }
    Button_Init();
    TimerSM_Init();

#if FM_STAGE >= 2
    OledUI_Init();
#endif
#if FM_STAGE >= 3
    AHT20_Init();
    EnvAlert_Init();
    EnvAlert_LedSet(0);
#endif

    FM_LOGI("FocusMate OH stage %d started", FM_STAGE);

    uint32_t loop = 0;
    __attribute__((unused)) FmEnvData env = {0.0f, 0.0f, 0};
    __attribute__((unused)) AlarmType lastAlarm = ALARM_NONE;

    while (1) {
        /* 1. 按键：去抖 + 短/长按事件（所有 stage 都启用） */
        ButtonEvent evt = Button_Scan();
        if (evt != BTN_EVT_NONE) {
#if FM_STAGE >= 3
            EnvAlert_OnKey();                          /* 响铃时任意按键确认/静音 */
#endif
            TimerSM_OnButton(evt);
            FM_LOGI("%s key -> %s",
                    (evt == BTN_EVT_LONG) ? "LONG" : "SHORT",
                    TimerSM_StateName(TimerSM_GetState()));
        }

#if FM_STAGE >= 3
        /* 2. 周期采样（每 2s），失败时旧值保留但 ok=0 */
        if (loop % FM_SAMPLE_EVERY == 0) {
            if (AHT20_Read(&env)) {
                FM_LOGI("T=%d.%d C H=%d.%d %%RH",
                        (int)(env.tempC * 10.0f + 0.5f) / 10,
                        (int)(env.tempC * 10.0f + 0.5f) % 10,
                        (int)(env.humi * 10.0f + 0.5f) / 10,
                        (int)(env.humi * 10.0f + 0.5f) % 10);
            } else {
                env.ok = 0;
                FM_LOGE("%s", "AHT20 read failed");
            }
        }

        /* 3. 状态机推进（倒计时到 0 -> DONE，只触发一次） */
        if (TimerSM_Tick()) {
            EnvAlert_BeepDone();
            FM_LOGI("%s", "timer finished -> DONE");
        }

        /* 4. 阈值告警（边沿触发 + 冷却节流） */
        AlarmType alarm = EnvAlert_Check(&env);
        if (alarm != lastAlarm) {
            FM_LOGI("alarm: %s", EnvAlert_Name(alarm));
            lastAlarm = alarm;
        }
#endif

#if FM_STAGE >= 2
        /* 5. UI 渲染（内部脏检查，内容不变不写总线） */
        if (loop % FM_UI_EVERY == 0) {
            FmUiModel ui = {
                .state = TimerSM_GetState(),
                .remainSec = TimerSM_GetRemainSec(),
#if FM_STAGE >= 3
                .env = &env,
                .alarm = alarm,
#else
                .env = NULL,
                .alarm = ALARM_NONE,
#endif
            };
            OledUI_Render(&ui);
        }
#endif

#if FM_STAGE >= 3
        /* 6. LED 与蜂鸣时序 */
        EnvAlert_LedSet((uint8_t)(!env.ok || alarm != ALARM_NONE));
        Beeper_Tick();
#endif

        loop++;
        usleep(FM_LOOP_MS * 1000);
    }
    return NULL;
}

static void FocusMateStart(void)
{
    osThreadAttr_t attr = {0};
    attr.name = "FocusMateTask";
    attr.stack_size = 4096;            /* printf/软浮点需要余量，2048 实测不够 */
    attr.priority = osPriorityNormal;
    if (osThreadNew((osThreadFunc_t)FocusMateTask, NULL, &attr) == NULL) {
        FM_LOGE("%s", "create task failed");
    }
}
SYS_RUN(FocusMateStart);   /* 【已恢复】业务按 FM_STAGE 分级启用 */

#ifndef FM_LOG_H
#define FM_LOG_H

/* 日志宏：发布版本把 FM_LOG_ENABLE 置 0，编译期剔除全部日志（省 flash 与 CPU） */
#define FM_LOG_ENABLE 1

#if FM_LOG_ENABLE
#include <stdio.h>
#define FM_LOGI(fmt, ...) (void)printf("[FM] " fmt "\r\n", ##__VA_ARGS__)
#define FM_LOGE(fmt, ...) (void)printf("[FM][E] " fmt "\r\n", ##__VA_ARGS__)
#else
#define FM_LOGI(fmt, ...) ((void)0)
#define FM_LOGE(fmt, ...) ((void)0)
#endif

#endif

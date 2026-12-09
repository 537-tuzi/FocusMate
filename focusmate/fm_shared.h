#ifndef FM_SHARED_H
#define FM_SHARED_H

#include <stdint.h>

/* 全项目统一的环境数据模型：模块间只传这一个结构体，避免散落的全局变量 */
typedef struct {
    float   tempC;   /* 温度 ℃ */
    float   humi;    /* 相对湿度 %RH */
    uint8_t ok;      /* 1 = 最近一次读取有效 */
} FmEnvData;

#endif

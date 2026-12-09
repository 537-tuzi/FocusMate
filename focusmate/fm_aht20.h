#ifndef FM_AHT20_H
#define FM_AHT20_H

#include "fm_shared.h"

void    AHT20_Init(void);
uint8_t AHT20_Read(FmEnvData *out);   /* 1=读取成功；连续失败自动软复位恢复 */

#endif

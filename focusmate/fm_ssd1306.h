#ifndef FM_SSD1306_H
#define FM_SSD1306_H

#include <stdint.h>

void SSD1306_Init(void);
void SSD1306_Fill(uint8_t fill);                                   /* 0x00=清屏 0xFF=全亮 */
void SSD1306_ShowString(uint8_t x, uint8_t page, const char *str); /* page 0~7, x 0~127 */

#endif

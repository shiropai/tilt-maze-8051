/* oled_i2c.h — 128x64 OLED（I2C），精簡自課堂實驗（ExploreEmbedded，BSD license）
 * 講義 Topic 3：晶片是 SSD1305（132 欄 RAM），指令和 SSD1306 相容，所以沿用 SSD1306_* 名稱 */
#ifndef _OLED_I2C_H_
#define _OLED_I2C_H_

#include "stdutils.h"

#define OLED_SlaveAddress      0x78    /* 0x3C << 1 */
#define SSD1306_COMMAND        0x00
#define SSD1306_DATA_CONTINUE  0x40

/* 畫面：8 行（line 0..7）× 128 點；每個字 6 點寬 → 一行約 21 字 */
void OLED_Init(void);
void OLED_Clear(void);
void OLED_SetCursor(uint8_t lineNumber, uint8_t cursorPosition);
void OLED_DisplayChar(uint8_t ch);              /* 只支援 font.h 的 FONT_CHARS；不在裡面的字（含小寫）顯示空白 */
/* 字串、數字的輸出在 main.c 的 out_str()（和 UART 共用同一套樣板），這裡不再提供 */

void oledSendCommand(uint8_t cmd);

#endif

/* max7219.h — 兩組 MAX7219：點矩陣（2 片串接）與七段顯示器（1 片）
 * 改寫自課堂 matrix / seven_segment / IR_sensor 實驗，三者共用 CLK、DIN，各自有 CS。 */
#ifndef MAX7219_H
#define MAX7219_H

#include "stdutils.h"

#define MAX7219_NOOP         0x00
#define MAX7219_DECODE_MODE  0x09
#define MAX7219_INTENSITY    0x0A
#define MAX7219_SCAN_LIMIT   0x0B
#define MAX7219_SHUT_DOWN    0x0C
#define MAX7219_DISPLAY_TEST 0x0F

/* 七段 Code-B 解碼的特殊字元 */
#define SEG_DASH   0x0A
#define SEG_BLANK  0x0F
#define SEG_DP     0x80     /* OR 上去會點亮小數點 */

void max7219_init(void);

/* 點矩陣畫面緩衝區（16 bytes）：matrix_fb[x] 是第 x 欄（x = 0..15，0..7 左片、8..15 右片），
 * 第 y 行（0 = 最上面）是 MX_ROWBIT(y) 那個位元。和課堂 matrix 範例一樣「一個 byte = 一欄」，
 * 所以 matrix_flush() 不用轉置，直接照欄送出。畫好之後呼叫 matrix_flush() 一次送出。
 * 遊戲直接把牆壁地圖放在這裡（見 main.c 的說明），所以沒有單點畫點的函式。
 * （不用指標當參數：SDCC 的通用指標一個要 3 bytes RAM） */
extern uint8_t matrix_fb[16];

/* 第 y 行在一欄裡是哪個位元（依 board.h 的 MATRIX_BIT0_IS_TOP）；MX_COL(b) 把「bit0 = 最上面」
 * 格式的一欄轉成實際格式（關卡資料用，編譯時就算好，不佔程式空間） */
#if MATRIX_BIT0_IS_TOP
#define MX_ROWBIT(y)  ((uint8_t)(1u << (y)))
#define MX_COL(b)     (b)
#else
#define MX_ROWBIT(y)  ((uint8_t)(0x80u >> (y)))
#define MX_COL(b)     ((((b) & 0x01) << 7) | (((b) & 0x02) << 5) | (((b) & 0x04) << 3) | (((b) & 0x08) << 1) | \
                       (((b) & 0x10) >> 1) | (((b) & 0x20) >> 3) | (((b) & 0x40) >> 5) | (((b) & 0x80) >> 7))
#endif
void matrix_clear_fb(void);
void matrix_flush(void);

/* 七段：digit = 0..7（0 = 最右邊），value = 0..9 或 SEG_DASH / SEG_BLANK，可 OR SEG_DP */
void seg_write_digit(uint8_t digit, uint8_t value);
/* 顯示多位數字由 game.asm 的 seg_time 負責（seg_show_uint 已刪除） */
void seg_clear(void);

#endif

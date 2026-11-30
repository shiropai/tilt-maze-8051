/* max7219.c
 *
 * 注意：MAX7219 不管 CS 是高是低都會把 CLK 上的資料移進移位暫存器，
 * 只有在 CS（LOAD）上升時才鎖存。所以和 MCP3202 共用 CLK/DIN 沒關係：
 * 下一次寫 MAX7219 時會先把舊資料完整推出去，再拉高 CS 鎖存。
 *
 * M2 起的改動（為了塞進 4 KB）：初始化改查表、刪掉 matrix_set_pixel 和 seg_show_uint。
 * 2026-11-30：比對課堂 Module2 matrix 範例後，點矩陣改成「一個 byte = 一欄」（digit = 欄），
 * 原本「digit = 行」的寫法在課堂的模組上會整個轉 90 度。 */
#include "board.h"
#include "max7219.h"

static void bus_send_byte(uint8_t b)
{
    uint8_t i;
    for (i = 0; i < 8; i++) {
        BUS_CLK = 0;
        BUS_DIN = (b & 0x80) ? 1 : 0;
        b <<= 1;
        BUS_CLK = 1;
    }
    BUS_CLK = 0;
}

/* 點矩陣兩片串接：先送「遠端」那片，再送「近端」那片，最後拉高 CS 一起鎖存 */
static void matrix_write_both(uint8_t addr, uint8_t far_data, uint8_t near_data)
{
    CS_MATRIX = 0;
    bus_send_byte(addr);
    bus_send_byte(far_data);
    bus_send_byte(addr);
    bus_send_byte(near_data);
    CS_MATRIX = 1;
}

static void seg_write_reg(uint8_t addr, uint8_t dat)
{
    CS_SEG = 0;
    bus_send_byte(addr);
    bus_send_byte(dat);
    CS_SEG = 1;
}

/* 初始化表：{暫存器, 點矩陣的值, 七段的值}，內容和課堂版本逐行寫的相同，改成查表省 flash。
 * 點矩陣：不解碼、掃 8 行、亮度 2；七段：Code-B 解碼（直接送 0~9）、掃 SEG_DIGITS 位、亮度 4 */
__code static const uint8_t max_init_tbl[] = {
    MAX7219_SHUT_DOWN,    0x01, 0x01,
    MAX7219_DISPLAY_TEST, 0x00, 0x00,
    MAX7219_DECODE_MODE,  0x00, 0xFF,
    MAX7219_SCAN_LIMIT,   0x07, SEG_DIGITS - 1,
    MAX7219_INTENSITY,    0x02, 0x04,
};

void max7219_init(void)
{
    uint8_t i;

    CS_MATRIX = 1;
    CS_SEG    = 1;
    CS_ADC    = 1;
    BUS_CLK   = 0;

    for (i = 0; i < sizeof(max_init_tbl); i += 3) {
        matrix_write_both(max_init_tbl[i], max_init_tbl[i + 1], max_init_tbl[i + 1]);
        seg_write_reg(max_init_tbl[i], max_init_tbl[i + 2]);
    }
    matrix_flush();             /* matrix_fb 開機時是 0（SDCC 啟動程式會清 RAM）→ 點矩陣全暗 */
    seg_clear();
}

uint8_t matrix_fb[16];

void matrix_clear_fb(void)
{
    uint8_t i;
    for (i = 0; i < 16; i++)
        matrix_fb[i] = 0;
}

/* 一個 byte = 一欄（課堂 matrix 範例的格式），digit d + 1 = 第 d 欄（或鏡像），近端／遠端兩片一起送 */
void matrix_flush(void)
{
    uint8_t d, c;
    for (d = 0; d < 8; d++) {
#if MATRIX_COL_REVERSED
        c = 7 - d;
#else
        c = d;
#endif
#if MATRIX_NEAR_IS_LEFT
        matrix_write_both(d + 1, matrix_fb[8 + c], matrix_fb[c]);     /* 遠端 = 右片、近端 = 左片 */
#else
        matrix_write_both(d + 1, matrix_fb[c], matrix_fb[8 + c]);
#endif
    }
}

void seg_write_digit(uint8_t digit, uint8_t value)
{
    seg_write_reg(digit + 1, value);
}

/* 七段顯示數字（seg_show_uint）已移到 game.asm（和 OLED、UART 共用同一個取位數的程式，省 flash） */

void seg_clear(void)
{
    uint8_t i;
    for (i = 0; i < SEG_DIGITS; i++)
        seg_write_digit(i, SEG_BLANK);
}

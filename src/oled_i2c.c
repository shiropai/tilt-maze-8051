/* oled_i2c.c — 沿用課堂實驗的初始化與游標設定。
 * 改動：初始化改查表、字元寫入改 burst、字型只放用得到的字（見 font.h）。
 * M3 起字串與數字改由 main.c 的 out_str() 處理，這裡的 OLED_DisplayString / OLED_DisplayUInt 已刪除（省 flash）。 */
#include "oled_i2c.h"
#include "i2c.h"
#include "font.h"

/* 初始化指令表（和課堂版本相同的指令與順序，只是改成查表 + 迴圈，省 flash） */
__code static const uint8_t oled_init_cmds[] = {
    0xA8, 0x3F,     /* MUX ratio */
    0xD3, 0x00,     /* display offset */
    0x40,           /* start line */
    0xA1,           /* segment re-map */
    0xC8,           /* COM scan direction */
    0xDA, 0x12,
    0x81, 0x7F,     /* contrast */
    0xA4,
    0xA6,           /* normal display */
    0xD5, 0x80,
    0x8D, 0x14,     /* charge pump */
    0xAF,           /* display ON */
};

void OLED_Init(void)
{
    uint8_t i;
    for (i = 0; i < sizeof(oled_init_cmds); i++)
        oledSendCommand(oled_init_cmds[i]);
    OLED_Clear();
}

/* 字元 → font.h 的索引：在 FONT_CHARS 裡找位置，找不到回傳 0（空白）。
 * 線性搜尋最多約 30 次比較（幾十 us），和 I2C 送一個字（約 2 ms）比起來可以忽略。 */
static uint8_t font_index(uint8_t ch)
{
    uint8_t i = 0;
    while (FONT_CHARS[i]) {
        if ((uint8_t)FONT_CHARS[i] == ch) return i;
        i++;
    }
    return 0;
}

/* 連續寫入（burst）：一次 Start + 位址 + 0x40，後面可以接任意多個資料 byte。
 * 課堂版本每個 byte 都重開一次 I2C 交易，一個字要 6 次；改成 1 次，快約 3 倍。 */
static void oled_data_begin(void)
{
    I2C_Start();
    I2C_SendByte(OLED_SlaveAddress);
    I2C_SendByte(SSD1306_DATA_CONTINUE);
}

static void oled_data_end(void)
{
    I2C_Stop();
}

void OLED_DisplayChar(uint8_t ch)
{
    uint8_t i, index;

    index = font_index(ch);
    index = (uint8_t)((index << 2) + index);            /* × 5，字型表 < 256 bytes，8 位元就夠 */
    oled_data_begin();
    for (i = 0; i < 5; i++)
        I2C_SendByte(OledFontTable[index + i]);
    I2C_SendByte(0x00);                                 /* 字距 */
    oled_data_end();
}

void OLED_Clear(void)
{
    uint8_t col, page;
    for (page = 0; page < 8; page++) {
        OLED_SetCursor(page, 0);
        oled_data_begin();
        for (col = 0; col < 128; col++)
            I2C_SendByte(0);
        oled_data_end();
    }
}

/* 課堂版本會把 column + 2：講義 Topic 3 p.14，SSD1305 有 132 欄（SEG0～131），模組只顯示第 2～129 欄 */
void OLED_SetCursor(uint8_t lineNumber, uint8_t cursorPosition)
{
    cursorPosition = cursorPosition + 2;
    oledSendCommand(0x0F & cursorPosition);
    oledSendCommand(0x10 | (cursorPosition >> 4));
    oledSendCommand(0xB0 | lineNumber);
}

void oledSendCommand(uint8_t cmd)
{
    Single_WriteI2C(OLED_SlaveAddress, SSD1306_COMMAND, cmd);
}

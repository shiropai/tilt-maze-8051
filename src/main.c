/******************************************************************************
 *  體感平衡迷宮 Tilt Maze — 8051 期末專題
 *
 *  這個檔案只做硬體初始化，然後呼叫 src/game.asm 的 game()（遊戲本體，組合語言）。
 *  為什麼遊戲用組合語言：AT89S51 只有 4 KB flash，C 版遊戲（3.2 KB）加上驅動放不下。
 *  C 版的完整遊戲邏輯保留在 test/ref/main_ref.c，當作閱讀 game.asm 的對照，
 *  也可以用 `make ref` 編成 8 KB 版本在模擬器上比較（見 test/README.md）。
 *
 *  板子相關的常數都從 inc/board.h 來，這裡轉成 __code 常數給 game.asm 讀，
 *  所以改接線、改方向時仍然只要改 board.h。
 ******************************************************************************/
#include "board.h"
#include "sys.h"              /* 中斷原型，一定要 include 在 main.c（SDCC 規定） */
#include "i2c.h"
#include "mpu6050.h"
#include "oled_i2c.h"
#include "max7219.h"

/* 給 game.asm 的常數（方向設定的說明見 board.h） */
__code const uint8_t tilt_reg[2]   = { 0x3B + 2 * TILT_X_AXIS, 0x3B + 2 * TILT_Y_AXIS };  /* 球的 x、y 各讀哪個 ACCEL_?OUT_H */
__code const uint8_t tilt_neg[2]   = { (TILT_X_SIGN < 0), (TILT_Y_SIGN < 0) };            /* 1 = 這一軸要反向 */
__code const uint8_t row_bit[8]    = { MX_ROWBIT(0), MX_ROWBIT(1), MX_ROWBIT(2), MX_ROWBIT(3),
                                       MX_ROWBIT(4), MX_ROWBIT(5), MX_ROWBIT(6), MX_ROWBIT(7) };  /* 第 y 行的位元 */
__code const uint8_t ir_wave_delta = IR_WAVE_DELTA;                                      /* 揮手門檻 */

void game(void);              /* src/game.asm，不會回來 */

void main(void)
{
    sys_init();
    SDA = 1;
    SCL = 1;
    max7219_init();
    OLED_Init();
    MPU6050_INIT();
    game();
}

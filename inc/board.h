/******************************************************************************
 *  board.h  —  體感平衡迷宮：所有腳位與硬體參數集中在這裡
 *
 *  晶片：AT89S51 — 4 KB flash、128 B 內部 RAM（2026-11-20 使用者確認）
 *        makefile 用 --code-size 4096 --iram-size 128 檢查，超過會編譯失敗。
 *
 *  ⚠ 標記「待確認」的項目還沒在實機上驗證。接線若和這裡不同，
 *    只改這個檔案，不要在各個驅動裡寫死腳位。
 ******************************************************************************/
#ifndef BOARD_H
#define BOARD_H

#include <8051.h>

/* ---------------- 系統時脈 ------------------------------------------------
 * 晶振 11.0592 MHz（2026-11-20 使用者確認）。TH1 = 0xFD 剛好 9600 baud。
 * 若換成 12 MHz 的板子，把 FOSC_11_0592MHZ 改成 0。 */
#define FOSC_11_0592MHZ     1

#if FOSC_11_0592MHZ
#define T0_RELOAD           26      /* 256 - 230 → 230 × 1.085 us ≈ 250 us   */
#define UART_TH1_9600       0xFD
#else
#define T0_RELOAD           6       /* 256 - 250 → 250 us @ 12 MHz          */
#define UART_TH1_9600       0xFD    /* 12 MHz 下約 8929 baud，誤差偏大       */
#endif

/* ---------------- I2C 匯流排：MPU6050 + OLED 共用 --------------------------
 * 兩個實驗（OLED_MPU6050）都用 P0_0 / P0_1，位址不衝突：
 *   MPU6050 = 0xD0 (0x68 << 1)，OLED = 0x78 (0x3C << 1)
 *   OLED 晶片依講義 Topic 3 是 SSD1305（132x64 RAM，模組只接第 2～129 欄），指令和 SSD1306 相容
 * 注意：七段實驗的 3x3 鍵盤也接在 P0，本專題不使用鍵盤。 */
#define SCL                 P0_0
#define SDA                 P0_1

/* ---------------- 序列匯流排：MAX7219 ×2 組 + MCP3202 ADC 共用 --------------
 * 參考 IR_sensor 實驗：CLK / DIN 共用，各元件用自己的 CS。
 *   BUS_CLK  → MAX7219 CLK、MCP3202 CLK
 *   BUS_DIN  → MAX7219 DIN、MCP3202 DIN
 *   BUS_MISO ← MCP3202 DOUT
 * 待確認：點矩陣模組（外接杜邦線）的 CS 要接到 CS_MATRIX。 */
#define BUS_CLK             P2_0
#define BUS_DIN             P2_1
#define BUS_MISO            P2_2
#define CS_ADC              P2_3    /* MCP3202 CS（IR 實驗的 LOAD）          */
#define CS_SEG              P2_4    /* 七段顯示器 MAX7219（IR 實驗的 LOAD_MAX）*/
#define CS_MATRIX           P2_5    /* 點矩陣 MAX7219 ×2 串接（待確認）       */

/* MCP3202 通道：IR 實驗中 ch1 = IR 感測器、ch0 = 可變電阻 */
#define ADC_CH_POT          0
#define ADC_CH_IR           1

/* 揮手開始：IR 讀值的高 8 位（0..255，= 讀值 / 16）和標題畫面剛出現時差超過這個數，就當作揮手（25 ≈ 原始讀值 400）。
 * 待確認：請在實機記下手遠、手近的讀值，取兩者差距的一半左右。 */
#define IR_WAVE_DELTA       25

/* ---------------- 點矩陣排列 -----------------------------------------------
 * 兩片 8x8 左右並排成 16 x 8 的場地。x = 0..15（左→右），y = 0..7（上→下）。
 * 依課堂 Module2 matrix 範例（main.c + write7219.c）確認的接法（2026-11-30 比對）：
 *   - MAX7219 的 digit 1..8 = 一片裡的「第 1..8 欄」（不是行！），digit 1 在最左邊
 *     （範例的 hi[] 每個 byte 是一欄，Writesingle7219(1, i, hi[shift + i - 1]) 由左往右排）
 *   - Writesingle7219(1, ...) = 近端那片（DIN 直接接 8051）= 左邊；(2, ...) = 遠端 = 右邊
 *   - 一個 byte 的 8 個 bit = 那一欄的 8 個點，bit0（LSB）在最上面：講義 Topic 2 第 12 頁
 *     「Displaying "Hi"」的表格把 LSB 畫在最上面一行，0xFA 那兩欄是 i（點在上面）→ MATRIX_BIT0_IS_TOP = 1
 *   - 講義第 16 頁：串接時先送的資料到最遠那片（其他片送 no-op），和 matrix_write_both 一樣
 * 實機畫面不對時，只改下面這 3 個設定，不用重接線：
 *   左右兩片對調 → MATRIX_NEAR_IS_LEFT；每片左右鏡像 → MATRIX_COL_REVERSED；上下顛倒 → MATRIX_BIT0_IS_TOP */
#define MATRIX_NEAR_IS_LEFT 1       /* 1 = 近端那片在左邊（課堂範例）           */
#define MATRIX_COL_REVERSED 0       /* 0 = digit 1 是最左欄（課堂範例）          */
#define MATRIX_BIT0_IS_TOP  1       /* 1 = bit0 是最上面那一點（講義 Topic 2 p.12）*/
#define MATRIX_W            16
#define MATRIX_H            8

/* ---------------- 七段顯示器 ---------------------------------------------- */
#define SEG_DIGITS          8       /* 8 位（2026-11-20 使用者確認）         */

/* ---------------- Port 3 ---------------------------------------------------
 * P3_0 RXD / P3_1 TXD : UART（Timer1 產生 9600 baud）
 * P3_2 INT0           : 暫停／開始鍵（下降緣觸發）
 * P3_3 INT1           : 選關／重來鍵（下降緣觸發）
 * P3_7                : 蜂鳴器（Hourglass 實驗的接法）
 *                       待確認：有源或無源。程式送方波，無源才會有不同音高 */
#define BTN_PAUSE           P3_2
#define BTN_SELECT          P3_3
#define BUZZER              P3_7

/* ---------------- LED（P1，低電位點亮） ----------------------------------- */
#define LED_PORT            P1

/* ---------------- MPU6050 軸向 ---------------------------------------------
 * 加速度計「朝上的軸讀正值、放低的軸讀負值」，所以球要往某方向滾 = 那個方向的軸讀值取負。
 * 2026-12-28 依使用者的板子照片修正（模組上印的箭頭）：OLED 字是正的時候，
 *     MPU 的 X 箭頭朝畫面下方（朝自己）、Y 箭頭朝畫面右方
 * 和課堂 Module3 OLED_MPU6050 練習的 ax = -accel_data[1]、ay = accel_data[0] 一致
 * （那裡的 ay 是「往上為正」；之前誤當成往下，所以上下相反）。
 *
 * MPU_LAYOUT 選點矩陣（球的畫面）怎麼擺，OLED 和 MPU6050 都照照片插在麵包板上：
 *   0 = 點矩陣和 OLED 同方向（預設）
 *   1 = 點矩陣和七段顯示器同方向（OLED 的字會是橫的）
 *
 *   TILT_x_AXIS：0 = MPU 的 X 軸（ACCEL_XOUT_H）、1 = MPU 的 Y 軸（ACCEL_YOUT_H）
 *   TILT_x_SIGN：+1 / -1
 * 實機上球往反方向跑 → 改 SIGN；球往「另一個軸」跑（往右傾卻往下滾）→ X、Y 的 AXIS 對調。 */
#ifndef MPU_LAYOUT
#define MPU_LAYOUT          0
#endif

#if MPU_LAYOUT == 0
#define TILT_X_AXIS         1       /* 球的 x（往右）= −Y */
#define TILT_X_SIGN         (-1)
#define TILT_Y_AXIS         0       /* 球的 y（往下）= −X */
#define TILT_Y_SIGN         (-1)
#else
#define TILT_X_AXIS         0       /* 球的 x（往右）= +X（X 箭頭朝左） */
#define TILT_X_SIGN         (+1)
#define TILT_Y_AXIS         1       /* 球的 y（往下）= −Y（Y 箭頭朝下） */
#define TILT_Y_SIGN         (-1)
#endif

#endif

/******************************************************************************
 *  體感平衡迷宮 Tilt Maze — 8051 期末專題　遊戲主程式（M2～M7）
 *
 *  ⚠ 這是「C 參考版」：燒進晶片的是 src/game.asm（組合語言版，邏輯一樣）。
 *    C 版加上驅動約 5.1 KB，放不進 AT89S51 的 4 KB，只能用 `make ref` 編成 8 KB 版本在模擬器上跑。
 *    已用 SDCC 編譯並在 test/sim 模擬器驗證過，沒有實機測試。
 *
 *  玩法：傾斜板子讓點矩陣上的球走迷宮，在倒數時間內滾到閃爍的終點。
 *  規格見 docs/SPEC.md。這個檔案取代 M1 的硬體測試版：M1 的物理（Q8.8、摩擦、速度上限）
 *  沿用下來，改成「格子 + 格內小數」兩個 8 位元變數，並加上牆壁碰撞。
 *
 *  狀態機：
 *    TITLE ─INT0／揮手／UART 's'─▶ CAL（放平 1 秒）─▶ READY（陷阱洞快閃 2 秒）─▶ PLAY
 *    PLAY ─INT0─▶ PAUSE ─INT0─▶ PLAY　　　PLAY ─INT1─▶ READY（重來本關，不扣命）
 *    PLAY ─到終點─▶ CLEAR ─▶ 下一關 READY；第 5 關之後 ─▶ RESULT（全破）
 *    PLAY ─掉洞／時間到─▶ FAIL（扣命）─▶ 同一關 READY；命用完 ─▶ RESULT（Game Over）
 *    RESULT ─INT0／INT1─▶ TITLE
 *
 *  為了塞進 4 KB flash / 128 B RAM 的做法：
 *    - 牆壁地圖直接放在點矩陣畫面緩衝區 matrix_fb（碰撞也查它），球、終點、陷阱洞只在
 *      送出畫面前暫時畫上去，送完就擦掉（它們永遠不會在牆上），省 16 bytes RAM。
 *    - OLED 和 UART 的文字都寫成「字串樣板」，由 out_str() 一個函式解讀（見 TXT_ 代碼），
 *      不用每個數字、每次換行都各呼叫一次函式。
 *    - 所有聲音都是 snd_tbl 裡的音符序列，由 snd_tick() 每個 frame 播一步，不卡住主迴圈。
 ******************************************************************************/
#include "board.h"
#include "sys.h"              /* 中斷原型，一定要 include 在 main.c */
#include "delay.h"
#include "i2c.h"
#include "mpu6050.h"
#include "oled_i2c.h"
#include "max7219.h"
#include "adc3202.h"
#include "levels.h"

#define FRAME_MS      20      /* 遊戲更新週期：50 Hz */
#define V_MAX         48      /* 每個 frame 最多移動 48/256 格 */
#define HIT_SPEED     12      /* 撞牆速度超過這個才發出「滴」，靠著牆休息時不會一直叫 */
#define LIVES_START   3

/* ---- 狀態 ---- */
#define ST_TITLE   0
#define ST_CAL     1
#define ST_READY   2
#define ST_PLAY    3
#define ST_PAUSE   4
#define ST_CLEAR   5
#define ST_FAIL    6
#define ST_RESULT  7

#define T_CAL      50         /* 各狀態停留的 frame 數（× 20 ms） */
#define T_READY    100
#define T_CLEAR    75
#define T_FAIL     60

/* 七段 Code-B 字元 */
#define SEG_L      0x0D
#define SEG_P      0x0E

/* ---- 音效表：每個音 = {半週期（250 us 為單位，255 = 休止）, 長度（frame）}，0 = 結束 ----
 * 半週期 1 = 2 kHz、2 = 1 kHz、3 ≈ 667 Hz、4 = 500 Hz、8 = 250 Hz */
#define SND_START   1
#define SND_READY   4
#define SND_HOLE    15
#define SND_TIMEUP  26
#define SND_CLEAR   29
#define SND_ALL     36
#define SND_OVER    47
#define SND_TICK    54
#define SND_HIGH    57
#define SND_LOW     60
#define SND_MID     63
__code static const uint8_t snd_tbl[] = {
    0,
    2, 8,  0,                                       /*  1 開始：中音一聲 */
    3, 3,  255, 30,  3, 3,  255, 30,  1, 10,  0,    /*  4 READY：嗶、嗶、高音 */
    2, 4,  3, 4,  4, 4,  6, 4,  8, 10,  0,          /* 15 掉洞：由高往下滑 */
    8, 30,  0,                                      /* 26 時間到：低音長音 */
    4, 6,  3, 6,  2, 14,  0,                        /* 29 過關：上升三音 */
    5, 6,  4, 6,  3, 6,  2, 6,  1, 20,  0,          /* 36 全破：上升五音 */
    8, 12,  255, 6,  10, 30,  0,                    /* 47 Game Over：兩聲低音 */
    1, 1,  0,                                       /* 54 撞牆：很短的高音 */
    1, 3,  0,                                       /* 57 選關／重來：短高音 */
    4, 5,  0,                                       /* 60 暫停：低音 */
    2, 5,  0,                                       /* 63 繼續：中音 */
};

/* ---- 字串樣板代碼（out_str 用） ----
 *   0x80 | 行      OLED 游標移到第「行」行最左邊
 *   0xC0 | 行      OLED 游標移到第「行」行、第 36 點（6 個字之後，放數字）
 *   TXT_CLS        清除 OLED
 *   TXT_LEVEL      關卡（1～5）        TXT_LIVES   剩下的命
 *   TXT_MODE       模式數字（0～2）     TXT_MODENM  模式名稱（EASY／NORMAL／HARD）
 *   TXT_DONE       過了幾關
 *   TXT_NUM4       num 的 4 位數（UART）  TXT_NUMT  num 顯示成「123.4」秒（OLED）
 *   '\n'           UART 換行（送出 \r\n） */
#define TXT_LEVEL   "\x01"
#define TXT_LIVES   "\x02"
#define TXT_MODE    "\x03"
#define TXT_MODENM  "\x04"
#define TXT_DONE    "\x05"
#define TXT_NUM4    "\x06"
#define TXT_NUMT    "\x07"
#define TXT_CLS     "\x08"

__code static const char * __code const mode_str[3] = { "EASY  ", "NORMAL", "HARD  " };
__code static const uint8_t row_bit[8]   = {MX_ROWBIT(0), MX_ROWBIT(1), MX_ROWBIT(2), MX_ROWBIT(3),
                                             MX_ROWBIT(4), MX_ROWBIT(5), MX_ROWBIT(6), MX_ROWBIT(7)};  /* 第 y 行的位元 */
__code static const uint8_t tilt_reg[2]  = {ACCEL_XOUT_H + 2 * TILT_X_AXIS, ACCEL_XOUT_H + 2 * TILT_Y_AXIS};
__code static const uint8_t lives_tbl[4] = {0x00, 0x01, 0x03, 0x07};   /* 剩幾命就亮幾顆 LED */
__code static const uint8_t lim_tbl[2]   = {MATRIX_W, MATRIX_H};

/* ---- 球：[0] = x 軸、[1] = y 軸 ----
 * （cell、frac、vel、state、level、lives 不加 static：test/sim 的模擬器要從 .map 找到位址） */
uint8_t  cell[2];      /* 所在格子（x 0..15、y 0..7） */
uint8_t  frac[2];      /* 格子內的位置（0..255，128 = 正中間） */
int8_t   vel[2];       /* 速度，1/256 格 / frame */
static int8_t   off[2];       /* 校正零點 */

uint8_t  state, st_t;  /* 目前狀態、進入狀態後的 frame 數（也拿來做閃爍、呼吸燈） */
static uint8_t  tick5;        /* 每 5 個 frame = 0.1 秒 */
uint8_t  level, start_level, lives, mode;
static uint8_t  goal, holes[3];
static uint16_t tleft;        /* 本關剩下的時間（0.1 秒） */
static uint16_t ttotal;       /* 所有過關時間的總和（0.1 秒） */
static uint16_t num;          /* 給 TXT_NUM4 / TXT_NUMT 顯示的數字 */
static uint8_t  ir_base;      /* 標題畫面剛出現時的 IR 讀值（高 8 位） */
static uint8_t  snd_i, snd_w; /* 音效播放位置、還要等幾個 frame */
static uint8_t  px_m;         /* px_sel() 算出的位元遮罩 */
static __bit    to_uart;      /* out_str 的輸出目標：0 = OLED、1 = UART */
static __bit    fail_hole;    /* FAIL 的原因：1 = 掉洞、0 = 時間到 */
static __bit    hit;

/* ===================== 聲音 ===================== */

static void snd_play(uint8_t i) { snd_i = i; snd_w = 0; }

static void snd_tick(void)
{
    uint8_t h, n;
    if (!snd_i) return;
    if (snd_w) { snd_w--; return; }
    h = snd_tbl[snd_i];
    if (!h) { snd_i = 0; return; }
    n = snd_tbl[snd_i + 1];
    if (h != 255) buzzer_beep(h, (uint16_t)n << 4);   /* 響 n × 16 ms，留一點間隔 */
    snd_w = n;
    snd_i += 2;
}

/* ===================== 文字輸出（OLED／UART 共用） ===================== */

static void out_raw(uint8_t c)
{
    if (to_uart) uart_putc(c);
    else         OLED_DisplayChar(c);
}

/* 10 的次方表（驅動程式的 pow10_tbl 已刪除，參考版自己留一份） */
__code static const uint16_t pow10_tbl[5] = {1, 10, 100, 1000, 10000};

static void out_num(uint16_t v, uint8_t w)  /* w 位數，補 0；用 pow10_tbl 一直減，不用除法 */
{
    uint8_t k = 5, d;
    while (k--) {
        d = '0';
        while (v >= pow10_tbl[k]) { v -= pow10_tbl[k]; d++; }
        if (k < w) out_raw(d);
    }
}

static void out_str(__code const char *s)
{
    uint8_t c;
    uint16_t q;
    __code const char *m;
    while ((c = *s++)) {
        if (c & 0x80)        OLED_SetCursor(c & 7, (c & 0x40) ? 36 : 0);
        else if (c == 1)     out_raw('1' + level);
        else if (c == 2)     out_raw('0' + lives);
        else if (c == 3)     out_raw('0' + mode);
        else if (c == 4)     { m = mode_str[mode]; while (*m) out_raw(*m++); }
        else if (c == 5)     out_raw('0' + level - start_level);
        else if (c == 6)     out_num(num, 4);
        else if (c == 7)     { q = 0;                 /* num → 「123.4」；num 會被用掉 */
                               while (num >= 10) { num -= 10; q++; }
                               out_num(q, 3);
                               out_raw('.');
                               out_raw('0' + (uint8_t)num); }
        else if (c == 8)     OLED_Clear();
        else if (c == '\n')  { out_raw('\r'); out_raw('\n'); }
        else                 out_raw(c);
    }
}

static void oled(__code const char *s) { to_uart = 0; out_str(s); }
static void uart(__code const char *s) { to_uart = 1; out_str(s); }

/* ===================== 點矩陣 ===================== */

/* 格子編號 (x << 4) | y → 回傳 matrix_fb 的索引（第 x 行 column），遮罩放在 px_m */
static uint8_t px_sel(uint8_t c)
{
    px_m = row_bit[c & 7];
    return (uint8_t)(c >> 4);
}
static void px_on(uint8_t c)  { uint8_t i = px_sel(c); matrix_fb[i] |= px_m; }
static void px_off(uint8_t c) { uint8_t i = px_sel(c); matrix_fb[i] &= (uint8_t)~px_m; }

static uint8_t ball_cell(void) { return (uint8_t)((cell[0] << 4) | cell[1]); }

/* 球：亮 6 暗 2 個 frame（快閃）；終點：亮暗各 16 個 frame（慢閃）；READY 時陷阱洞快閃 */
static void render(void)
{
    uint8_t b = ball_cell(), i;
    if (state == ST_CLEAR || state == ST_RESULT) {   /* 這兩個狀態只顯示畫面緩衝區本身 */
        matrix_flush();
        return;
    }
    if (state == ST_READY && (st_t & 4))
        for (i = 0; i < 3; i++) px_on(holes[i]);
    if (st_t & 16) px_on(goal);
    if ((st_t & 7) < 6) px_on(b);
    matrix_flush();
    for (i = 0; i < 3; i++) px_off(holes[i]);
    px_off(goal);
    px_off(b);
}

/* ===================== 感測器、物理 ===================== */

static int8_t raw_tilt(uint8_t a)           /* 只讀高位元組：±2g 時 1g ≈ 64 */
{
    return (int8_t)readByte(MPU6050_ADDRESS, tilt_reg[a]);   /* 球的 x、y 各讀哪一軸見 board.h */
}

static void calibrate(void)
{
    int16_t s;
    uint8_t a, i;
    for (a = 0; a < 2; a++) {               /* 只在開始遊戲時做一次（約 0.2 秒），不在遊戲迴圈裡 */
        s = 0;
        for (i = 0; i < 16; i++) {
            s += raw_tilt(a);
            delay_ms(5);
        }
        off[a] = (int8_t)(s >> 4);
    }
}

/* 一個軸的物理：傾斜 → 速度（含摩擦）→ 位置。
 * 要跨進新的格子時，如果那格出界或是牆，就留在原格、速度反向減半。
 * 兩軸分開算（先 x 再 y），球才會沿著牆滑。 */
static void axis_step(uint8_t a)
{
    int8_t  t = (int8_t)(raw_tilt(a) - off[a]);
    int8_t  v = vel[a];
    int16_t n;
    uint8_t nc, c;

    if (a ? (TILT_Y_SIGN < 0) : (TILT_X_SIGN < 0)) t = -t;
    t >>= 3;                        /* EASY：傾斜 / 8 */
    v += t;
    if (mode)      v += t;          /* NORMAL：傾斜 / 4 */
    if (mode == 2) v += t;          /* HARD：傾斜 × 3/8 */
    v -= v >> 4;                    /* 摩擦 */
    if (v >  V_MAX) v =  V_MAX;
    if (v < -V_MAX) v = -V_MAX;

    n  = (int16_t)frac[a] + v;      /* -48 .. 303：高位元組就是要移動的格數（-1、0、+1） */
    nc = cell[a] + (uint8_t)(n >> 8);
    if (nc != cell[a]) {
        c = a ? (uint8_t)((cell[0] << 4) | nc) : (uint8_t)((nc << 4) | cell[1]);
        if (nc >= lim_tbl[a] || (matrix_fb[px_sel(c)] & px_m)) {
            if (v > HIT_SPEED || v < -HIT_SPEED) hit = 1;
            vel[a] = -(v >> 1);
            return;
        }
        cell[a] = nc;
    }
    frac[a] = (uint8_t)n;
    vel[a]  = v;
}

/* ===================== 關卡、時間 ===================== */

static uint16_t level_time(void)            /* 本關的時間限制（0.1 秒） */
{
    uint8_t c = levels[(uint8_t)(level * LV_SIZE) + LV_TIME];
    return ((uint16_t)c << 3) + ((uint16_t)c << 1);    /* × 10，不連結乘法函式庫 */
}

static void load_level(void)
{
    uint8_t i, b = (uint8_t)(level * LV_SIZE);
    for (i = 0; i < 16; i++)
        matrix_fb[i] = levels[b + i];
    i = levels[b + LV_START];
    cell[0] = i >> 4;
    cell[1] = i & 7;
    frac[0] = 128;
    frac[1] = 128;
    vel[0]  = 0;
    vel[1]  = 0;
    goal     = levels[b + LV_GOAL];
    holes[0] = levels[b + LV_HOLE];
    holes[1] = levels[b + LV_HOLE + 1];
    holes[2] = levels[b + LV_HOLE + 2];
    tleft = level_time();
}

static void seg_time(uint16_t v)            /* 七段右 4 位：「45.6」（組語版是 seg_nw） */
{
    uint8_t k = 4, d;
    while (k--) {
        d = 0;
        while (v >= pow10_tbl[k]) { v -= pow10_tbl[k]; d++; }
        if (k == 1) d |= SEG_DP;
        seg_write_digit(k, d);
    }
}

/* ===================== 狀態切換 ===================== */

static void goto_state(uint8_t s)
{
    uint8_t i;
    state = s;
    st_t = 0;

    switch (s) {
    case ST_TITLE:
        level = start_level;
        load_level();
        oled(TXT_CLS "\x80" "TILT MAZE" "\x82" "MODE: " TXT_MODENM
             "\x83" "LEVEL:" TXT_LEVEL "\x85" "WAVE OR PRESS");
        for (i = 0; i < SEG_DIGITS; i++) seg_write_digit(i, SEG_DASH);
        ir_base = (uint8_t)(adc3202_read(ADC_CH_IR) >> 4);
        break;

    case ST_CAL:
        oled(TXT_CLS "\x83" "HOLD FLAT");
        led_set(0xFF, 16);
        snd_play(SND_START);
        break;

    case ST_READY:
        load_level();
        oled("\xC0" TXT_LEVEL "\xC1" TXT_LIVES "\x84" "         " "\x85" "            ");
        seg_clear();
        seg_write_digit(7, SEG_L);
        seg_write_digit(6, level + 1);
        seg_time(tleft);
        led_set(lives_tbl[lives], 16);
        snd_play(SND_READY);
        uart("LEVEL " TXT_LEVEL "\n");
        break;

    case ST_PAUSE:
        seg_write_digit(4, SEG_P);
        oled("\x84" "PAUSED");
        snd_play(SND_LOW);
        uart("PAUSE\n");
        break;

    case ST_CLEAR:
        num = level_time() - tleft;
        ttotal += num;
        uart("CLEAR " TXT_LEVEL " T=" TXT_NUM4 "\n");
        oled("\x84" "CLEAR" "\x85" "TIME:" TXT_NUMT);   /* TXT_NUMT 會用掉 num，所以放在 UART 之後 */
        led_set(0xFF, 16);
        snd_play(SND_CLEAR);
        break;

    case ST_FAIL:
        lives--;
        led_set(lives_tbl[lives], 16);
        oled("\xC1" TXT_LIVES);
        if (fail_hole) { oled("\x84" "HOLE");    snd_play(SND_HOLE);   uart("HOLE "); }
        else           { oled("\x84" "TIME UP"); snd_play(SND_TIMEUP); uart("TIMEUP "); }
        uart(TXT_LEVEL " LIFE=" TXT_LIVES "\n");
        break;

    case ST_RESULT:
        if (lives) { oled(TXT_CLS "\x80" "ALL CLEAR"); snd_play(SND_ALL); }
        else       { oled(TXT_CLS "\x80" "GAME OVER"); snd_play(SND_OVER); }
        num = ttotal;
        uart("END C=" TXT_DONE " T=" TXT_NUM4 "\n");
        oled("\x82" "LEVELS:" TXT_DONE "\x83" "TIME:" TXT_NUMT "\x86" "PRESS TO RESTART");
        matrix_clear_fb();
        seg_clear();
        seg_time(ttotal);
        break;
    }
}

/* ===================== 主程式 ===================== */

void main(void)
{
    uint8_t  last = 0, b, i, d;
    __bit    e0, e1;

    sys_init();
    SDA = 1;
    SCL = 1;
    max7219_init();
    OLED_Init();
    MPU6050_INIT();

    snd_play(SND_START);
    uart("READY\n");
    goto_state(ST_TITLE);

    while (1) {
        /* 電腦端指令：s / p 等於按 INT0，r 等於按 INT1 */
        b = (uint8_t)uart_getc();           /* 沒有新字元時回傳 0 */
        if (b == 's' || b == 'p') evt_pause = 1;
        if (b == 'r')             evt_select = 1;

        /* 每 20 ms 一個 frame（只比低 8 位，差值一樣正確）。OLED 寫字卡住的時間不追趕。 */
        b = (uint8_t)sys_ms();
        if ((uint8_t)(b - last) < FRAME_MS)
            continue;
        last = b;
        st_t++;
        snd_tick();

        /* 按鍵事件：每個 frame 取出並清掉，在不需要的狀態按了也不會留到下一個狀態 */
        e0 = evt_pause;  evt_pause = 0;
        e1 = evt_select; evt_select = 0;

        switch (state) {
        case ST_TITLE:
            /* 呼吸燈 */
            d = st_t & 31;
            led_set(0xFF, (d < 16) ? d : (uint8_t)(31 - d));
            /* 旋鈕 → 三段模式（只看高 4 位：0..15） */
            if ((st_t & 7) == 0) {
                d = (uint8_t)(adc3202_read(ADC_CH_POT) >> 8);
                d = (d < 5) ? 0 : (d < 11) ? 1 : 2;
                if (d != mode) { mode = d; oled("\xC2" TXT_MODENM); }
            }
            /* INT1：換起始關卡 */
            if (e1) {
                if (++start_level >= LV_COUNT) start_level = 0;
                level = start_level;
                load_level();
                oled("\xC3" TXT_LEVEL);
                snd_play(SND_HIGH);
            }
            /* 揮手：IR 讀值和基準差太多（進入標題 0.5 秒後才開始偵測） */
            d = (uint8_t)(adc3202_read(ADC_CH_IR) >> 4);
            d = (d > ir_base) ? d - ir_base : ir_base - d;
            if (e0 || (st_t > 25 && d > IR_WAVE_DELTA))
                goto_state(ST_CAL);
            break;

        case ST_CAL:
            if (st_t >= T_CAL) {            /* 開始一場新遊戲 */
                calibrate();
                lives  = LIVES_START;
                ttotal = 0;
                level  = start_level;
                oled(TXT_CLS "\x80" "LEVEL:" "\x81" "LIVES:" "\x82" "MODE: " TXT_MODENM);
                uart("START M" TXT_MODE "\n");
                goto_state(ST_READY);
            }
            break;

        case ST_READY:
            if (st_t >= T_READY) {
                state = ST_PLAY;
                tick5 = 0;
            }
            break;

        case ST_PLAY:
            hit = 0;
            axis_step(0);
            axis_step(1);
            if (hit && !snd_i) snd_play(SND_TICK);

            b = ball_cell();
            /* M7 熱感應：LED 亮度 = 16 − 到終點的距離（|dx| + |dy|），越近越亮，最暗 2 */
            d = (b >> 4) - (goal >> 4);
            if ((int8_t)d < 0) d = -d;
            i = (b & 7) - (goal & 7);
            if ((int8_t)i < 0) i = -i;
            d = 16 - d - i;
            if ((int8_t)d < 2) d = 2;
            led_set(lives_tbl[lives], d);

            if (b == goal) { goto_state(ST_CLEAR); break; }
            if (b == holes[0] || b == holes[1] || b == holes[2]) {
                fail_hole = 1;
                goto_state(ST_FAIL);
                break;
            }
            if (++tick5 >= 5) {             /* 每 0.1 秒：倒數 */
                tick5 = 0;
                if (--tleft == 0) { fail_hole = 0; goto_state(ST_FAIL); break; }
                seg_time(tleft);
            }
            if (e0) goto_state(ST_PAUSE);
            else if (e1) { snd_play(SND_HIGH); goto_state(ST_READY); }
            break;

        case ST_PAUSE:
            d = st_t & 31;
            led_set(lives_tbl[lives], (d < 16) ? d : (uint8_t)(31 - d));
            if (e0) {
                state = ST_PLAY;
                seg_write_digit(4, SEG_BLANK);
                oled("\x84" "      ");
                snd_play(SND_MID);
                uart("RESUME\n");
            }
            break;

        case ST_CLEAR:
            if ((st_t & 7) == 0 && st_t < 40)   /* 整片反相閃 4 次（之後會重新載入關卡） */
                for (i = 0; i < 16; i++) matrix_fb[i] ^= 0xFF;
            if (st_t >= T_CLEAR) {
                if (++level >= LV_COUNT) goto_state(ST_RESULT);
                else                     goto_state(ST_READY);
            }
            break;

        case ST_FAIL:
            if (st_t >= T_FAIL)
                goto_state(lives ? ST_READY : ST_RESULT);
            break;

        case ST_RESULT:
            led_set(0xFF, (lives || (st_t & 16)) ? 16 : 0);    /* 全破：全亮；Game Over：閃 */
            if (e0 || e1) goto_state(ST_TITLE);
            break;
        }

        render();
    }
}

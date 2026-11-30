/* sys.c — 見 sys.h 的資源分配說明 */
#include "board.h"
#include "sys.h"

#define DEBOUNCE_MS   150             /* 要放得進 uint8_t（< 256） */

/* ---- Timer0 時基 ---- */
static volatile uint16_t ms_count;

/* ---- LED PWM ---- */
static volatile uint8_t  pwm_phase;   /* 0..15；低 2 位同時當 1 ms 的分頻（4 × 250 us = 1 ms） */
static volatile uint8_t  led_mask;
static volatile uint8_t  led_duty;    /* 0..16 */

/* ---- 蜂鳴器 ---- */
static volatile uint16_t bz_ms;
static volatile uint8_t  bz_half;
static volatile uint8_t  bz_div;

/* ---- 按鍵 ---- */
volatile __bit evt_pause;
volatile __bit evt_select;
/* 去彈跳倒數（ms）：按下後 150 ms 內的中斷都不算。Timer0 每 1 ms 減 1。
 * M1 原本存「上次按鍵時間」的低 8 位再相減，但 ms 每 256 ms 繞一圈，過一陣子再按時差值變成亂數，
 * 約六成的按鍵會被誤判成彈跳而漏掉（模擬器測出來的），所以改成倒數。 */
static volatile uint8_t db_int0, db_int1;

/* ---- UART ---- */
/* 接收只留最後一個字元：遊戲迴圈每圈都會讀，而且電腦端指令只有一個字（s / p / r），
 * 不需要環形緩衝區（省 9 bytes RAM，128 bytes 的 RAM 不夠堆疊用） */
static volatile __bit   tx_ready;
static volatile uint8_t rx_ch;

void sys_init(void)
{
    BUZZER    = 0;
    LED_PORT  = 0xFF;                 /* LED 全滅（低電位點亮） */
    BTN_PAUSE = 1;                    /* 準雙向 I/O 當輸入前先寫 1 */
    BTN_SELECT = 1;

    TMOD = 0x22;                      /* T1 mode 2（baud）、T0 mode 2（250 us 時基） */
    TH0  = T0_RELOAD;
    TL0  = T0_RELOAD;
    TH1  = UART_TH1_9600;
    TL1  = UART_TH1_9600;
    SCON = 0x50;                      /* UART mode 1，允許接收 */
    tx_ready = 1;

    IT0 = 1;                          /* INT0 下降緣觸發 */
    IT1 = 1;                          /* INT1 下降緣觸發 */
    PT0 = 1;                          /* Timer0 高優先權，PWM 與聲音比較穩 */

    ET0 = 1;
    EX0 = 1;
    EX1 = 1;
    ES  = 1;
    TR0 = 1;
    TR1 = 1;
    EA  = 1;
}

uint16_t sys_ms(void)
{
    uint16_t t;
    ET0 = 0;                          /* 16-bit 變數要原子讀取 */
    t = ms_count;
    ET0 = 1;
    return t;
}

/* ===================== 中斷服務程式 ===================== */

void timer0_isr(void) __interrupt(1)
{
    /* 軟體 PWM：16 階，週期 4 ms（250 Hz），肉眼不會閃 */
    pwm_phase = (pwm_phase + 1) & 0x0F;
    LED_PORT = (pwm_phase < led_duty) ? (uint8_t)~led_mask : 0xFF;

    /* 蜂鳴器方波 */
    if (bz_ms) {
        if (--bz_div == 0) {
            bz_div = bz_half;
            BUZZER = !BUZZER;
        }
    } else {
        BUZZER = 0;
    }

    /* 1 ms 計數（pwm_phase 每 4 次中斷低 2 位回到 0） */
    if ((pwm_phase & 3) == 0) {
        ms_count++;
        if (bz_ms) bz_ms--;
        if (db_int0) db_int0--;
        if (db_int1) db_int1--;
    }
}

void int0_isr(void) __interrupt(0)
{
    if (!db_int0) {
        db_int0 = DEBOUNCE_MS;
        evt_pause = 1;
    }
}

void int1_isr(void) __interrupt(2)
{
    if (!db_int1) {
        db_int1 = DEBOUNCE_MS;
        evt_select = 1;
    }
}

void uart_isr(void) __interrupt(4)
{
    if (RI) {
        rx_ch = SBUF;
        RI = 0;
    }
    if (TI) {
        TI = 0;
        tx_ready = 1;
    }
}

/* ===================== LED / 蜂鳴器 ===================== */

void led_set(uint8_t mask, uint8_t duty)
{
    led_mask = mask;
    led_duty = duty;                  /* 呼叫端保證 0..16 */
}

void buzzer_beep(uint8_t half_period, uint16_t duration_ms)
{
    ET0 = 0;
    bz_half = half_period;
    bz_div  = half_period;
    bz_ms   = duration_ms;
    ET0 = 1;
}

/* ===================== UART ===================== */

void uart_putc(char c)
{
    while (!tx_ready);
    tx_ready = 0;
    SBUF = c;
}

char uart_getc(void)
{
    char c;
    ES = 0;                           /* 讀和清要一起做，中間不能被 UART 中斷插進來 */
    c = rx_ch;
    rx_ch = 0;
    ES = 1;
    return c;
}

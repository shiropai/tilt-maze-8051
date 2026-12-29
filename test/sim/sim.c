/* sim.c — 體感平衡迷宮的「虛擬硬體」測試台（沒有板子也能跑完整遊戲流程）
 *
 * 沿用 Project 3 的模擬器架構：用 emu8051（Jari Komppa，MIT 授權，見 emu/LICENSE）執行 main.hex，
 * 並在腳位上接上用軟體模擬的元件（接法和 inc/board.h 相同）：
 *   P0.0/P0.1  I2C：OLED（0x78，SSD1305 132 欄（講義 Topic 3），畫面是第 2～129 欄）、MPU6050（0xD0）
 *
 * 硬體「方向」照課堂範例建模（2026-11-30），用來抓畫面轉向、軸向寫錯的問題：
 *   點矩陣：digit 1..8 = 一片的第 1..8 欄（digit 1 在最左），近端那片在左，bit0 = 最上面一點
 *           （課堂 Module2 matrix 範例；bit 的上下是推測，和 board.h 的 MATRIX_BIT0_IS_TOP 一樣）
 *   MPU6050：依板子照片（2026-12-28）：X 箭頭朝畫面下方、Y 箭頭朝畫面右方，放低的軸讀負值，也就是
 *           板子右邊放低 → Y 軸讀值變負；板子下面（靠自己那邊）放低 → X 軸讀值變負
 *           環境變數 MPU_LAYOUT=1：點矩陣相對 OLED 轉 90 度（X 箭頭朝左、Y 箭頭朝下）
 *   OLED：  課堂初始化（A1 + C8）= 畫面正的；程式送了別的方向指令就報錯
 *   P2.0/P2.1  序列匯流排 CLK / DIN
 *   P2.2/P2.3  MCP3202 DOUT / CS（CH0 = 可變電阻、CH1 = IR，由情境決定）
 *   P2.5       點矩陣 MAX7219 ×2 CS（近端那片在左邊）
 *   P1         LED（低電位亮），統計每顆的亮度
 *   P3.2/P3.3  INT0 / INT1 按鍵　　P3.0/P3.1  UART（9600 baud）　　P3.7  蜂鳴器
 *
 * 用法：sim main.hex obj/main.map 情境檔 [秒數]
 *   main.map 用來找 _state、_level、_cell、_frac、_vel、_levels 的位址（自動駕駛、狀態紀錄用）
 *
 * 情境檔每行：時間(秒) 指令 [參數]
 *   TX n / TY n     把板子往右（TX > 0，右邊放低）／往下（TY > 0，下面放低）傾斜，n = 加速度高位元組（1g ≈ 64）
 *                   模擬器依上面的 MPU6050 擺法換算成 X、Y 軸讀值
 *   CHECKMAP        比對點矩陣「實際畫面」和 test/scenarios/levels.txt 的本關地圖（球、終點、洞的格子除外）
 *   EXPECT x0 x1 y0 y1  球的格子要在這個範圍內，而且點矩陣上「在閃的點」也要在球的格子（方向測試用）
 *   POT n / IR n    ADC 讀值（0..4095）
 *   INT0 / INT1     按一下按鍵
 *   RX c            電腦送一個字元給 8051
 *   AUTO 1 / AUTO 0 自動駕駛開／關：在 PLAY 狀態時用 BFS 找路，傾斜板子讓球走到終點（避開陷阱洞）
 *   AUTO 2          自動駕駛故意走向本關第一個陷阱洞（測掉洞）
 *   SNAP            印出點矩陣、LED
 *   OLED name       檢查 OLED 方向設定和課堂範例一樣（A1 + C8），而且只寫在看得到的第 2～129 欄；
 *                   再把畫面存成 obj/oled_name.pgm（玩家看到的樣子，128×64 放大 4 倍）
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "emu/emu8051.h"

#define CYC_PER_SEC 921600.0            /* 11.0592 MHz / 12 */

static struct em8051 cpu;
static unsigned long long cyc;
static double now(void) { return cyc / CYC_PER_SEC; }
static int errors;

/* ---------------- 字型（從 inc/font.h 讀，用來把 OLED 畫面解碼成文字） ---------------- */
#define __code
#define static
#include "../../inc/font.h"
#undef static

/* ---------------- 符號位址（從 .map 讀） ---------------- */
static int sym_state = -1, sym_level = -1, sym_cell = -1, sym_frac = -1, sym_vel = -1, sym_levels = -1, sym_lives = -1, sym_tleft = -1;
static void load_map(const char *fn)
{
    FILE *f = fopen(fn, "r"); char line[512];
    if (!f) { printf("找不到 %s，自動駕駛無法使用\n", fn); return; }
    while (fgets(line, sizeof line, f)) {
        unsigned int a; char name[128]; char *q = line;
        while (*q == ' ') q++;
        if (q[0] == 'C' && q[1] == ':') q += 2;      /* code 區的符號前面有「C:」 */
        if (sscanf(q, " %x %127s", &a, name) != 2) continue;
        if (!strcmp(name, "_state"))  sym_state = a;
        if (!strcmp(name, "_level"))  sym_level = a;
        if (!strcmp(name, "_cell"))   sym_cell = a;
        if (!strcmp(name, "_frac"))   sym_frac = a;
        if (!strcmp(name, "_vel"))    sym_vel = a;
        if (!strcmp(name, "_levels")) sym_levels = a;
        if (!strcmp(name, "_lives"))  sym_lives = a;
        if (!strcmp(name, "_tleft"))  sym_tleft = a;
    }
    fclose(f);
}
static int ram(int a) { return a < 0 ? -1 : cpu.mLowerData[a & 0x7F]; }

/* ---------------- 情境 ---------------- */
#define MAXSC 512
static double sc_t[MAXSC]; static char sc_cmd[MAXSC][10]; static int sc_arg[MAXSC], sc_a[MAXSC][4], nsc, sc_next;
static char sc_name[MAXSC][16];             /* OLED 指令的檔名 */
static int tx, ty, pot = 2000, ir = 300, autopilot;      /* tx / ty：板子實際的傾斜（往右、往下為正） */

/* 關卡文字圖（tools/maze.py 產生的 test/scenarios/levels.txt）：自動駕駛和 CHECKMAP 用 */
static char lv_map[5][8][17];
static void load_levels(const char *fn)
{
    FILE *f = fopen(fn, "r"); char line[64]; int L = 0, y = 0;
    if (!f) { printf("找不到 %s，自動駕駛／CHECKMAP 無法使用\n", fn); return; }
    while (L < 5 && fgets(line, sizeof line, f)) {
        if (line[0] == '\n') continue;
        memcpy(lv_map[L][y], line, 16); lv_map[L][y][16] = 0;
        if (++y == 8) { y = 0; L++; }
    }
    fclose(f);
}
static int lv_wall(int L, int x, int y) { return lv_map[L][y][x] == '#'; }
static int lv_find(int L, char c, int k)       /* 第 k 個 c 的格子 (x << 4) | y，沒有回傳 -1 */
{
    int x, y;
    for (y = 0; y < 8; y++) for (x = 0; x < 16; x++) if (lv_map[L][y][x] == c && k-- == 0) return (x << 4) | y;
    return -1;
}

/* ---------------- I2C 匯流排 ---------------- */
static int scl = 1, sda = 1, slave_sda = 1;
enum { IDLE, ADDR, WR, RD };
static int st = IDLE, wbit, rbit, dev, to_read, master_ack, acked;
static unsigned char sh, rbyte;

static unsigned char oram[8][132];                /* SSD1305：132 欄，模組只看得到第 2～129 欄 */
static int o_ctrl, o_co, o_dc, o_args, o_page, o_col, o_on, o_a1, o_c8, oled_bytes, o_hidden;
static unsigned char o_cmd;
static void oled_byte(unsigned char b)
{
    oled_bytes++;
    if (o_ctrl) { o_co = b >> 7; o_dc = (b >> 6) & 1; o_ctrl = 0; return; }
    if (o_dc) { if (o_col < 132) oram[o_page][o_col] = b; if (o_col < 2 || o_col > 129) o_hidden++; o_col++; }
    else if (o_args) o_args--;
    else {
        o_cmd = b;
        if (b >= 0xB0 && b <= 0xB7) o_page = b & 7;
        else if (b <= 0x0F) o_col = (o_col & 0xF0) | b;
        else if (b >= 0x10 && b <= 0x18) o_col = ((b & 0x0F) << 4) | (o_col & 0x0F);
        else if (b == 0xAF) o_on = 1;
        else if (b == 0xAE) o_on = 0;
        else if (b == 0xA1) o_a1 = 1;
        else if (b == 0xA0) o_a1 = 0;
        else if (b == 0xC8) o_c8 = 1;
        else if (b == 0xC0) o_c8 = 0;
        else if (b == 0xA8 || b == 0xD3 || b == 0xDA || b == 0x81 || b == 0xD5 || b == 0x8D ||
                 b == 0xD9 || b == 0xDB || b == 0x20) o_args = 1;
        else if (b == 0x21 || b == 0x22 || b == 0xA3) o_args = 2;
    }
    if (o_co) o_ctrl = 1;
}

/* MPU6050：寫入第一個 byte 是暫存器位址，之後讀取從那個位址開始 */
static int m_ptr, m_wcount, mpu_reads, mpu_awake;
static unsigned char mpu_reg(int r)
{
    mpu_reads++;
    if (getenv("MPU_LAYOUT") && atoi(getenv("MPU_LAYOUT")) == 1) {
        if (r == 0x3B) return (unsigned char)(tx);   /* X 箭頭朝左：右邊放低 → 正 */
        if (r == 0x3D) return (unsigned char)(-ty);  /* Y 箭頭朝下：下面放低 → 負 */
    }
    if (r == 0x3B) return (unsigned char)(-ty);      /* X 箭頭朝下：下面放低 → 負 */
    if (r == 0x3D) return (unsigned char)(-tx);      /* Y 箭頭朝右：右邊放低 → 負 */
    if (r == 0x3F) return 64;            /* Z = 1g */
    if (r == 0x75) return 0x68;
    return 0;
}

static void byte_in(void)
{
    if (st == ADDR) {
        if (sh == 0x78) { dev = 1; st = WR; o_ctrl = 1; slave_sda = 0; }
        else if (sh == 0xD0) { dev = 2; st = WR; m_wcount = 0; slave_sda = 0; }
        else if (sh == 0xD1) { dev = 2; to_read = 1; slave_sda = 0; }
        else { printf("ERR t=%.3f I2C 位址 %02X 沒有裝置\n", now(), sh); errors++; st = IDLE; }
    } else if (st == WR) {
        if (dev == 1) oled_byte(sh);
        else { if (m_wcount == 0) m_ptr = sh; else { if (m_ptr == 0x6B && sh == 0) mpu_awake = 1; m_ptr++; } m_wcount++; }
        slave_sda = 0;
    }
}
static void scl_rise(void)
{
    if (st == ADDR || st == WR) { if (wbit < 8) { sh = (sh << 1) | sda; wbit++; } else if (wbit == 8) wbit = 9; }
    else if (st == RD) { if (rbit < 8) rbit++; else if (rbit == 8) { master_ack = sda; rbit = 9; } }
}
static void scl_fall(void)
{
    if (st == ADDR || st == WR) {
        if (wbit == 8 && !acked) { acked = 1; byte_in(); }
        else if (wbit == 9) {
            slave_sda = 1; wbit = 0; sh = 0; acked = 0;
            if (to_read) { to_read = 0; st = RD; rbyte = mpu_reg(m_ptr++); rbit = 0; slave_sda = rbyte >> 7; }
        }
    } else if (st == RD) {
        if (rbit < 8) slave_sda = (rbyte >> (7 - rbit)) & 1;
        else if (rbit == 8) slave_sda = 1;
        else if (master_ack == 0) { rbyte = mpu_reg(m_ptr++); rbit = 0; slave_sda = rbyte >> 7; }
        else { st = IDLE; slave_sda = 1; }
    }
}
static void bus_update(void)
{
    unsigned char p = cpu.mSFR[REG_P0];
    int nscl = p & 1, nsda = ((p >> 1) & 1) & slave_sda;
    if (nscl == scl && nscl == 1 && nsda != sda) {
        if (!nsda) { st = ADDR; wbit = 0; sh = 0; to_read = 0; acked = 0; slave_sda = 1; nsda = (p >> 1) & 1; }
        else { st = IDLE; slave_sda = 1; }
    }
    sda = nsda;
    if (nscl != scl) { scl = nscl; if (scl) scl_rise(); else scl_fall(); }
    sda = ((p >> 1) & 1) & slave_sda;
}
static void p0_write(struct em8051 *c, uint8_t r) { (void)c; (void)r; bus_update(); }
static uint8_t p0_read(struct em8051 *c, uint8_t r)
{ (void)r; return (c->mSFR[REG_P0] & ~0x02) | ((((c->mSFR[REG_P0] >> 1) & 1) & slave_sda) << 1); }

/* ---------------- P2：MCP3202 + 點矩陣 MAX7219 ×2 ---------------- */
static int p2_clk = 0, a_cs = 1, mat_cs = 1;
static int a_state, a_cfg, a_cfgbits, a_out, a_val, a_dout = 1, adc_reads[2];
static unsigned long long shreg;           /* MAX7219 移位暫存器（兩片都一直在移，只有 CS 上升才鎖存） */
static unsigned char mat[2][8];  /* mat[0] = 近端、mat[1] = 遠端 */
static int mat_writes, mat_inited;
static void mat_frame(void);
static void p2_write(struct em8051 *c, uint8_t r)
{
    unsigned char p = c->mSFR[REG_P2]; (void)r;
    int clk = p & 1, din = (p >> 1) & 1, cs = (p >> 3) & 1, mcs = (p >> 5) & 1;
    if (cs != a_cs) { a_cs = cs; a_state = 0; a_dout = 1; }
    if (clk != p2_clk) {
        p2_clk = clk;
        if (clk) shreg = (shreg << 1) | din;
        if (!a_cs && clk) {
            if (a_state == 0) { if (din) { a_state = 1; a_cfg = 0; a_cfgbits = 0; } }
            else if (a_state == 1) {
                a_cfg = (a_cfg << 1) | din;
                if (++a_cfgbits == 3) {
                    int ch = (a_cfg >> 1) & 1;
                    a_state = 2; a_out = 0; a_val = (ch ? ir : pot) & 0xFFF; adc_reads[ch]++;
                    if (!(a_cfg & 4) || !(a_cfg & 1)) { printf("ERR t=%.3f ADC 設定 %d\n", now(), a_cfg); errors++; }
                }
            }
        } else if (!a_cs && !clk && a_state == 2) {
            a_dout = a_out == 0 ? 0 : a_out <= 12 ? (a_val >> (12 - a_out)) & 1 : 0;
            a_out++;
        }
    }
    if (mcs != mat_cs) {
        mat_cs = mcs;
        if (mcs) {
            int a0 = (shreg >> 8) & 0x0F, a1 = (shreg >> 24) & 0x0F;
            if (a0 >= 1 && a0 <= 8) mat[0][a0 - 1] = shreg & 0xFF;
            if (a1 >= 1 && a1 <= 8) mat[1][a1 - 1] = (shreg >> 16) & 0xFF;
            if (a0 == 0x0C) mat_inited = 1;
            mat_writes++;
            if (a0 == 8) mat_frame();          /* 第 8 欄送完 = 一整個畫面 */
        }
    }
}
static uint8_t p2_read(struct em8051 *c, uint8_t r)
{ (void)r; return (c->mSFR[REG_P2] & ~0x04) | ((((c->mSFR[REG_P2] >> 2) & 1) & a_dout) << 2); }

/* 16 x 8 實際畫面（課堂 matrix 範例的接法）：x 0..7 是左片（近端）、8..15 是右片（遠端），
 * digit (x & 7) + 1 = 那一欄，bit y = 第 y 行（bit0 = 最上面） */
static int pix(int x, int y) { return (mat[x < 8 ? 0 : 1][x & 7] >> y) & 1; }
static int blink_cnt[16][8], last_pix[16][8];    /* 每個點亮暗切換的次數（找「在閃的球」） */
static double left_chk; static int left_ok;
static double fr_last = -1, fr_sum, fr_max; static int fr_n;   /* 遊戲中（PLAY）兩個 frame 的間隔 */
static void mat_frame(void)
{
    int x, y;
    if (sym_state >= 0 && ram(sym_state) == 3) {
        if (fr_last >= 0) { double d = now() - fr_last; fr_sum += d; fr_n++; if (d > fr_max) fr_max = d; }
        fr_last = now();
    } else fr_last = -1;
    for (x = 0; x < 16; x++) for (y = 0; y < 8; y++) {
        int v = pix(x, y);
        if (v != last_pix[x][y]) { blink_cnt[x][y]++; last_pix[x][y] = v; }
    }
}

/* ---------------- 蜂鳴器 ---------------- */
static int buz; static double b_first = -1, b_last = -1; static long b_toggles;
static int nbeep; static double beep_s[512], beep_e[512]; static long beep_n[512];
static void beep_flush(void)
{
    if (b_first >= 0 && nbeep < 512) { beep_s[nbeep] = b_first; beep_e[nbeep] = b_last; beep_n[nbeep] = b_toggles; nbeep++; }
    b_first = -1; b_toggles = 0;
}
static void p3_write(struct em8051 *c, uint8_t r)
{
    int nb = (c->mSFR[REG_P3] >> 7) & 1; (void)r;
    if (nb != buz) {
        buz = nb;
        if (b_first >= 0 && now() - b_last > 0.003) beep_flush();
        if (b_first < 0) b_first = now();
        b_last = now(); b_toggles++;
    }
}

/* ---------------- UART ---------------- */
static char uline[256]; static int ulen; static long long tx_done_at = -1;
static void sbuf_write(struct em8051 *c, uint8_t r)
{
    unsigned char ch = c->mSFR[REG_SBUF]; (void)r;
    if (tx_done_at >= 0) { printf("ERR t=%.3f UART 上一個字還沒送完就寫 SBUF\n", now()); errors++; }
    tx_done_at = cyc + 960;               /* 10 bits @ 9600 baud ≈ 1.04 ms */
    if (ch == '\n') { uline[ulen] = 0; printf("UART t=%7.3f | %s\n", now(), uline); ulen = 0; }
    else if (ch != '\r' && ulen < 255) uline[ulen++] = ch;
}

/* ---------------- LED 亮度統計 ---------------- */
static long led_on[8], led_n;

/* ---------------- 輸出 ---------------- */
/* OLED 方向檢查 + 存圖。課堂 OLED 範例用 A1（左右翻）+ C8（上下翻），模組正放時字是正的；
 * 程式送別的組合，實機上畫面會鏡像或倒過來 */
static void decode_line(int page, char *out);
static void oled_dump(const char *name)
{
    char fn[96]; FILE *f; int X, Y, k, used = 0;
    if (!o_on) { printf("ERR t=%.3f OLED 還沒開（沒送 0xAF）\n", now()); errors++; }
    if (!o_a1 || !o_c8) {
        printf("ERR t=%.3f OLED 方向和課堂範例不同：%s、%s → 實機上畫面會%s\n", now(),
               o_a1 ? "A1" : "A0", o_c8 ? "C8" : "C0", !o_a1 && !o_c8 ? "倒過來" : !o_a1 ? "左右鏡像" : "上下顛倒");
        errors++;
    }
    used = o_hidden;                       /* SSD1305 的 RAM 有 132 欄，模組只接到第 2～129 欄 */
    if (used) { printf("ERR t=%.3f OLED 有 %d 個 byte 寫在看不到的第 0、1、130、131 欄（+2 偏移沒算對）\n", now(), used); errors++; }
    snprintf(fn, sizeof fn, "obj/oled_%s.pgm", name);
    f = fopen(fn, "wb");
    if (!f) return;
    fprintf(f, "P5 %d %d 255\n", 128 * 4, 64 * 4);
    for (Y = 0; Y < 64 * 4; Y++)
        for (X = 0; X < 128 * 4; X++) {
            int x = X / 4, y = Y / 4;
            fputc(((oram[y >> 3][x + 2] >> (y & 7)) & 1) ? 255 : 0, f);   /* 每個 byte 的 bit0 在上面 */
        }
    fclose(f);
    for (k = 0; k < 8; k++) { char l[32]; decode_line(k, l); if (l[0]) printf("OLED t=%7.3f 第 %d 行 |%s\n", now(), k, l); }
    printf("CHECK t=%7.3f OLED 方向 A1+C8 和課堂範例一樣，畫面存到 %s\n", now(), fn);
}

static void decode_line(int page, char *out)
{
    int x, n = 0, g, k, nch = (int)strlen(FONT_CHARS);
    for (x = 2; x + 5 <= 128; x += 6) {
        char ch = '?';
        for (g = 0; g < nch; g++) {
            for (k = 0; k < 5 && OledFontTable[g * 5 + k] == oram[page][x + k]; k++);
            if (k == 5) { ch = FONT_CHARS[g]; break; }
        }
        out[n++] = ch;
    }
    while (n > 0 && out[n - 1] == ' ') n--;
    out[n] = 0;
}
static void snap(void)
{
    int x, y;
    printf("SNAP t=%7.3f LED 亮度", now());
    for (x = 7; x >= 0; x--) printf(" %3.0f%%", led_n ? 100.0 * led_on[x] / led_n : 0);
    printf("\n");
    for (y = 0; y < 8; y++) {
        printf("     |");
        for (x = 0; x < 16; x++) putchar(pix(x, y) ? '#' : '.');
        printf("|\n");
    }
    memset(led_on, 0, sizeof led_on); led_n = 0;
}

/* ---------------- 自動駕駛 ---------------- */
static unsigned char code_mem[65536];
static void autopilot_step(void)
{
    static int dist[16][8];
    int L = ram(sym_level), cx = ram(sym_cell), cy = ram(sym_cell + 1), x, y, k, changed;
    int goal = lv_find(L < 0 || L > 4 ? 0 : L, 'G', 0);
    int tgt = (autopilot == 2 && lv_find(L, 'H', 0) >= 0) ? lv_find(L, 'H', 0) : goal;   /* AUTO 2：故意走向第一個陷阱洞 */
    int gx = tgt >> 4, gy = tgt & 7;
    int nx = cx, ny = cy, best;
    int px, py, vx, vy;
    if (L < 0 || L > 4 || cx > 15 || cy > 7) return;
    for (x = 0; x < 16; x++) for (y = 0; y < 8; y++) dist[x][y] = 999;
    dist[gx][gy] = 0;
    do {                                    /* 從終點往回算距離（簡單的 Bellman-Ford，16 x 8 很小） */
        changed = 0;
        for (x = 0; x < 16; x++) for (y = 0; y < 8; y++) {
            int hole = 0;
            if (lv_wall(L, x, y)) continue;
            for (k = 0; k < 3; k++) { int h = lv_find(L, 'H', k); if (h >= 0 && h != tgt && (h >> 4) == x && (h & 7) == y) hole = 1; }
            if (hole) continue;
            best = dist[x][y];
            if (x > 0 && dist[x - 1][y] + 1 < best) best = dist[x - 1][y] + 1;
            if (x < 15 && dist[x + 1][y] + 1 < best) best = dist[x + 1][y] + 1;
            if (y > 0 && dist[x][y - 1] + 1 < best) best = dist[x][y - 1] + 1;
            if (y < 7 && dist[x][y + 1] + 1 < best) best = dist[x][y + 1] + 1;
            if (best < dist[x][y]) { dist[x][y] = best; changed = 1; }
        }
    } while (changed);
    best = dist[cx][cy];
    if (cx > 0 && dist[cx - 1][cy] < best) { best = dist[cx - 1][cy]; nx = cx - 1; ny = cy; }
    if (cx < 15 && dist[cx + 1][cy] < best) { best = dist[cx + 1][cy]; nx = cx + 1; ny = cy; }
    if (cy > 0 && dist[cx][cy - 1] < best) { best = dist[cx][cy - 1]; nx = cx; ny = cy - 1; }
    if (cy < 7 && dist[cx][cy + 1] < best) { best = dist[cx][cy + 1]; nx = cx; ny = cy + 1; }
    /* 目標 = 下一格的正中間；PD 控制：想要的速度和位置誤差成正比，傾斜量 = 速度差 */
    px = cx * 256 + ram(sym_frac); py = cy * 256 + ram(sym_frac + 1);
    vx = (signed char)ram(sym_vel); vy = (signed char)ram(sym_vel + 1);
    {
        int ex = nx * 256 + 128 - px, ey = ny * 256 + 128 - py;
        int dvx = ex / 8, dvy = ey / 8, rx, ry;
        if (dvx > 20) dvx = 20; if (dvx < -20) dvx = -20;
        if (dvy > 20) dvy = 20; if (dvy < -20) dvy = -20;
        rx = (dvx - vx) * 6; ry = (dvy - vy) * 6;
        if (rx > 90) rx = 90; if (rx < -90) rx = -90;
        if (ry > 90) ry = 90; if (ry < -90) ry = -90;
        tx = rx;            /* 想往右就把板子右邊放低（實際的傾斜，和 board.h 的設定無關） */
        ty = ry;
        if (getenv("APDBG")) printf("AP t=%.2f cell=(%d,%d) frac=(%d,%d) v=(%d,%d) next=(%d,%d) dist=%d tilt=(%d,%d)\n",
                                    now(), cx, cy, ram(sym_frac), ram(sym_frac + 1), vx, vy, nx, ny, best, tx, ty);
    }
}

/* ---------------- 讀 Intel HEX ---------------- */
int load_obj(struct em8051 *c, char *fn)
{
    FILE *f = fopen(fn, "r"); char line[1024]; int n = 0;
    if (!f) return -1;
    while (fgets(line, sizeof line, f)) {
        unsigned int len, addr, type, b, sum, i;
        if (line[0] != ':') continue;
        sscanf(line + 1, "%2x%4x%2x", &len, &addr, &type);
        sum = len + (addr >> 8) + (addr & 255) + type;
        for (i = 0; i <= len; i++) { sscanf(line + 9 + i * 2, "%2x", &b); sum += b; if (i < len && type == 0) c->mCodeMem[(addr + i) & 0xFFFF] = b; }
        if (sum & 255) { printf("HEX checksum 錯誤：%s", line); return -2; }
        if (type == 1) break;
        n++;
    }
    fclose(f); return n;
}
static void except(struct em8051 *c, int code)
{
    if (code == EXCEPTION_IRET_ACC_MISMATCH || code == EXCEPTION_IRET_PSW_MISMATCH || code == EXCEPTION_IRET_SP_MISMATCH ||
        code == EXCEPTION_ACC_TO_A || code == EXCEPTION_STACK) {
        printf("ERR t=%.3f CPU 例外 %d PC=%04X\n", now(), code, c->mPC); errors++;
    }
}

/* ---------------- 方向檢查 ---------------- */
/* 點矩陣實際畫面 vs 關卡文字圖：牆要亮、空地要暗（球、終點、陷阱洞的格子會閃，不檢查） */
static void check_map(void)
{
    int L = ram(sym_level), x, y, bad = 0, c = ram(sym_cell) * 16 + ram(sym_cell + 1);
    if (L < 0 || L > 4) { printf("ERR t=%.3f CHECKMAP：關卡編號 %d 不對\n", now(), L); errors++; return; }
    for (y = 0; y < 8; y++) for (x = 0; x < 16; x++) {
        char m = lv_map[L][y][x];
        if (m == 'S' || m == 'G' || m == 'H' || ((x << 4) | y) == (((c >> 4) << 4) | (c & 15))) continue;
        if (pix(x, y) != (m == '#')) bad++;
    }
    if (bad) {
        printf("ERR t=%.3f CHECKMAP 第 %d 關：點矩陣有 %d 個點和地圖不一樣（畫面方向錯了？）\n", now(), L + 1, bad);
        for (y = 0; y < 8; y++) {
            printf("     地圖 |%s|  畫面 |", lv_map[L][y]);
            for (x = 0; x < 16; x++) putchar(pix(x, y) ? '#' : '.');
            printf("|\n");
        }
        errors++;
    } else printf("CHECK t=%7.3f 第 %d 關的點矩陣畫面和地圖一致（128 點）\n", now(), L + 1);
}
/* 球的格子在 [x0,x1] × [y0,y1]，而且點矩陣上那一格真的在閃（球亮 6 暗 2 個 frame） */
static void expect_ball(int *a)
{
    int cx = ram(sym_cell), cy = ram(sym_cell + 1), n = (cx >= 0 && cx < 16 && cy >= 0 && cy < 8) ? blink_cnt[cx][cy] : 0;
    if (cx < a[0] || cx > a[1] || cy < a[2] || cy > a[3]) {
        printf("ERR t=%.3f EXPECT：球在 (%d,%d)，應該在 x %d～%d、y %d～%d（傾斜方向錯了？）\n", now(), cx, cy, a[0], a[1], a[2], a[3]);
        errors++;
    } else if (n < 2) {
        printf("ERR t=%.3f EXPECT：球的格子是 (%d,%d)，但點矩陣上那一點沒有在閃（畫面方向錯了？）\n", now(), cx, cy);
        errors++;
    } else printf("CHECK t=%7.3f 球在 (%d,%d)，點矩陣上那一點也在閃 → 方向正確\n", now(), cx, cy);
    memset(blink_cnt, 0, sizeof blink_cnt);
}

int main(int argc, char **argv)
{
    static unsigned char xdata[256];
    char prev[8][64] = {{0}}, work[8][64] = {{0}}, cur_l[8][64];
    double stable_at = -1;
    double secs = argc > 4 ? atof(argv[4]) : 30, next_snap = 0;
    int i, p, x, sp_max = 0, last_state = -1, last_level = -1;
    static const char *stname[] = {"TITLE", "CAL", "READY", "PLAY", "PAUSE", "CLEAR", "FAIL", "RESULT"};
    FILE *f;
    if (argc < 4) { printf("用法：sim main.hex main.map 情境檔 [秒數]\n"); return 1; }
    load_map(argv[2]);
    load_levels(getenv("LEVELS") ? getenv("LEVELS") : "test/scenarios/levels.txt");
    f = fopen(argv[3], "r");
    if (f) {
        char line[256];
        while (nsc < MAXSC && fgets(line, sizeof line, f)) {
            char a[16] = ""; double t; int n;
            if (line[0] == '#' || line[0] == '\n') continue;
            n = sscanf(line, "%lf %9s %15s %d %d %d", &t, sc_cmd[nsc], a, &sc_a[nsc][1], &sc_a[nsc][2], &sc_a[nsc][3]);
            if (n < 2) continue;
            sc_a[nsc][0] = atoi(a);
            strcpy(sc_name[nsc], a);
            sc_t[nsc] = t; sc_arg[nsc] = (!strcmp(sc_cmd[nsc], "RX")) ? a[0] : atoi(a);
            nsc++;
        }
        fclose(f);
    }

    memset(&cpu, 0, sizeof cpu);
    cpu.mCodeMem = code_mem; cpu.mCodeMemMaxIdx = 0xFFFF;
    cpu.mExtData = xdata; cpu.mExtDataMaxIdx = 0xFF;
    if (getenv("RAM256")) { static unsigned char upper[128]; cpu.mUpperData = upper; }   /* 只給 8052 測試用 */
    cpu.except = except;
    reset(&cpu, 1);
    for (i = 0; i < 128; i++) cpu.mLowerData[i] = (unsigned char)(i * 37 + 11);
    for (p = 0; p < 8; p++) for (x = 0; x < 128; x++) oram[p][x] = (unsigned char)(p * 31 + x * 7);
    if (load_obj(&cpu, argv[1]) < 0) { printf("無法載入 %s\n", argv[1]); return 1; }
    cpu.sfrwrite[REG_P0] = p0_write; cpu.sfrread[REG_P0] = p0_read;
    cpu.sfrwrite[REG_P2] = p2_write; cpu.sfrread[REG_P2] = p2_read;
    cpu.sfrwrite[REG_P3] = p3_write;
    cpu.sfrwrite[REG_SBUF] = sbuf_write;

    while (now() < secs) {
        tick(&cpu); cyc++;
        if (cpu.mSFR[REG_SP] > sp_max) sp_max = cpu.mSFR[REG_SP];
        if (tx_done_at >= 0 && (long long)cyc >= tx_done_at) {
            tx_done_at = -1;
            cpu.mSFR[REG_SCON] |= 0x02;    /* TI */
            if (cpu.mSFR[REG_IE] & IEMASK_ES) cpu.serial_interrupt_trigger = 1;
        }
        /* 情境事件 */
        while (sc_next < nsc && sc_t[sc_next] <= now()) {
            char *c = sc_cmd[sc_next]; int a = sc_arg[sc_next];
            if (!strcmp(c, "TX")) { tx = a; printf("EVENT t=%7.3f 板子往%s傾斜 %d\n", now(), a >= 0 ? "右" : "左", a < 0 ? -a : a); }
            else if (!strcmp(c, "TY")) { ty = a; printf("EVENT t=%7.3f 板子往%s傾斜 %d\n", now(), a >= 0 ? "下" : "上", a < 0 ? -a : a); }
            else if (!strcmp(c, "CHECKMAP")) check_map();
            else if (!strcmp(c, "EXPECT")) expect_ball(sc_a[sc_next]);
            else if (!strcmp(c, "POT")) pot = a;
            else if (!strcmp(c, "IR")) ir = a;
            else if (!strcmp(c, "INT0")) { cpu.mSFR[REG_TCON] |= TCONMASK_IE0; printf("EVENT t=%7.3f 按 INT0\n", now()); }
            else if (!strcmp(c, "INT1")) { cpu.mSFR[REG_TCON] |= TCONMASK_IE1; printf("EVENT t=%7.3f 按 INT1\n", now()); }
            else if (!strcmp(c, "RX")) {
                cpu.mSFR[REG_SBUF] = (unsigned char)a; cpu.mSFR[REG_SCON] |= 0x01; cpu.serial_interrupt_trigger = 1;
                printf("EVENT t=%7.3f 電腦送出 '%c'\n", now(), a);
            }
            else if (!strcmp(c, "AUTO")) { autopilot = a; if (!a) { tx = 0; ty = 0; } }
            else if (!strcmp(c, "SNAP")) snap();
            else if (!strcmp(c, "OLED")) oled_dump(sc_name[sc_next]);
            else { printf("情境指令看不懂：%s\n", c); }
            sc_next++;
        }
        /* LED（低電位亮） */
        if ((cyc & 63) == 0) {
            unsigned char l = cpu.mSFR[REG_P1];
            for (i = 0; i < 8; i++) if (!((l >> i) & 1)) led_on[i]++;
            led_n++;
        }
        if (now() >= next_snap) {
            int s = ram(sym_state), L = ram(sym_level);
            next_snap += 0.01;
            if (autopilot) { if (s == 3) autopilot_step(); else { tx = 0; ty = 0; } }
            if (s != last_state || (s == 2 && L != last_level)) {
                printf("STATE t=%7.3f %s", now(), (s >= 0 && s < 8) ? stname[s] : "?");
                if (sym_level >= 0) printf("  關卡 %d", L + 1);
                if (sym_lives >= 0) printf("  命 %d", ram(sym_lives));
                printf("\n");
                last_state = s; last_level = L;
            }
            /* 遊戲中每秒檢查一次：OLED 第 3 行的倒數和 RAM 的 tleft 最多差 0.2 秒 */
            if (sym_tleft >= 0 && s == 3 && last_state == 3 && now() - left_chk > 1.0) {
                char l[64]; int a, b, t = ram(sym_tleft) | ram(sym_tleft + 1) << 8;
                left_chk = now();
                decode_line(3, l);
                if (sscanf(l, "LEFT %d.%d", &a, &b) == 2) {
                    int d = a * 10 + b - t;
                    if (d < -2 || d > 2) { printf("ERR t=%.3f OLED 倒數 [%s]，tleft = %d\n", now(), l, t); errors++; }
                    else left_ok++;
                }
            }
            /* OLED：畫面停止變化 60 ms 之後才印（不印寫到一半的畫面） */
            for (p = 0; p < 8; p++) decode_line(p, cur_l[p]);
            if (memcmp(work, cur_l, sizeof work)) { memcpy(work, cur_l, sizeof work); stable_at = now(); }
            else if (stable_at >= 0 && now() - stable_at > 0.06) {
                stable_at = -1;
                if (memcmp(prev, cur_l, sizeof prev)) {
                    printf("OLED t=%7.3f |", now());
                    for (p = 0; p < 8; p++) if (cur_l[p][0]) printf(" %d:%s |", p, cur_l[p]);
                    printf("\n");
                    memcpy(prev, cur_l, sizeof prev);
                }
            }
        }
    }
    if (b_first >= 0) beep_flush();
    if (getenv("BEEPS"))
        for (i = 0; i < nbeep; i++)
            printf("BEEP %7.3f ~ %7.3f  長 %.3f s  %.0f Hz\n", beep_s[i], beep_e[i], beep_e[i] - beep_s[i],
                   beep_n[i] / 2.0 / (beep_e[i] - beep_s[i] + 1e-9));
    if (left_ok) printf("STAT OLED 倒數檢查通過 %d 次\n", left_ok);
    if (fr_n) printf("STAT 遊戲中 frame 間隔：平均 %.1f ms、最長 %.1f ms\n", 1000 * fr_sum / fr_n, 1000 * fr_max);
    printf("STAT PC=%04X  ", cpu.mPC);
    printf("STAT 嗶聲 %d 段  MPU 讀取 %d  ADC 讀取 POT %d / IR %d  OLED 位元組 %d  點矩陣寫入 %d  SP 最大 0x%02X  錯誤 %d\n",
           nbeep, mpu_reads, adc_reads[0], adc_reads[1], oled_bytes, mat_writes, sp_max, errors);
    return errors ? 2 : 0;
}

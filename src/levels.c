/* levels.c — 5 關迷宮資料（M2 新增，不是沿用課堂實驗）
 *
 * ⚠ 這個檔案由 tools/maze.py 產生，要改關卡請改 maze.py 裡的文字圖再執行一次。
 * 圖例：# 牆　S 起點　G 終點　H 陷阱洞（每關開始時快閃 2 秒，之後隱藏）
 * 難度：第 1、2 關沒有洞，第 3 關 1 個、第 4 關 2 個、第 5 關 3 個；時間 60 → 35 秒。
 * 格式見 inc/levels.h。 */
#include "board.h"
#include "max7219.h"    /* MX_COL()：依 board.h 的 MATRIX_BIT0_IS_TOP 決定位元順序 */
#include "levels.h"

__code const uint8_t levels[LV_COUNT * LV_SIZE] = {
    /* 第 1 關：時間 60 秒 */
    /* S............... */
    /* #############... */
    /* ................ */
    /* ...############# */
    /* ................ */
    /* #############... */
    /* ................ */
    /* G............... */
    MX_COL(0x22), MX_COL(0x22), MX_COL(0x22), MX_COL(0x2A), MX_COL(0x2A), MX_COL(0x2A), MX_COL(0x2A), MX_COL(0x2A),
    MX_COL(0x2A), MX_COL(0x2A), MX_COL(0x2A), MX_COL(0x2A), MX_COL(0x2A), MX_COL(0x08), MX_COL(0x08), MX_COL(0x08),
    0x00, 0x07, 0x07, 0x07, 0x07, 60,
    /* 第 2 關：時間 50 秒 */
    /* S..#.....#...... */
    /* .#.#.###.#.####. */
    /* .#...#...#....#. */
    /* .#####.#####..#. */
    /* .....#.....#.##. */
    /* ####.#.###.#.... */
    /* ...#...#...####. */
    /* .#...#...#.....G */
    MX_COL(0x20), MX_COL(0xAE), MX_COL(0x28), MX_COL(0x6B), MX_COL(0x08), MX_COL(0xBE), MX_COL(0x02), MX_COL(0x6A),
    MX_COL(0x28), MX_COL(0xAF), MX_COL(0x08), MX_COL(0x7A), MX_COL(0x42), MX_COL(0x52), MX_COL(0x5E), MX_COL(0x00),
    0x00, 0xF7, 0xF7, 0xF7, 0xF7, 50,
    /* 第 3 關：時間 45 秒 */
    /* S...#........... */
    /* .##.#.#########. */
    /* .#..#.#.......#. */
    /* .#.##.#.#####.#. */
    /* .#....#.#...#... */
    /* .######.#.#.###. */
    /* ........#.#.H... */
    /* #########.#....G */
    MX_COL(0x80), MX_COL(0xBE), MX_COL(0xA2), MX_COL(0xA8), MX_COL(0xAF), MX_COL(0xA0), MX_COL(0xBE), MX_COL(0x82),
    MX_COL(0xFA), MX_COL(0x0A), MX_COL(0xEA), MX_COL(0x0A), MX_COL(0x3A), MX_COL(0x22), MX_COL(0x2E), MX_COL(0x00),
    0x00, 0xF7, 0xC6, 0xF7, 0xF7, 45,
    /* 第 4 關：時間 40 秒 */
    /* S....H.......... */
    /* ..........H..... */
    /* .############... */
    /* .#..........#.#. */
    /* .#.########.#.#. */
    /* .#.#......#.#.#. */
    /* ...#.####.#...#. */
    /* ####......#####G */
    MX_COL(0x80), MX_COL(0xBC), MX_COL(0x84), MX_COL(0xF4), MX_COL(0x14), MX_COL(0x54), MX_COL(0x54), MX_COL(0x54),
    MX_COL(0x54), MX_COL(0x14), MX_COL(0xF4), MX_COL(0x84), MX_COL(0xBC), MX_COL(0x80), MX_COL(0xF8), MX_COL(0x00),
    0x00, 0xF7, 0x50, 0xA1, 0xF7, 40,
    /* 第 5 關：時間 35 秒 */
    /* S.#......#...... */
    /* ..#.####.#.####. */
    /* #.#.#..#...#..#. */
    /* ..#.#H.#####.##. */
    /* .##.#.....H...#. */
    /* .#..####.#.##.#. */
    /* .#.##....#..#H.. */
    /* ...#..#.###.#.#G */
    MX_COL(0x04), MX_COL(0x70), MX_COL(0x1F), MX_COL(0xC0), MX_COL(0x7E), MX_COL(0x22), MX_COL(0xA2), MX_COL(0x2E),
    MX_COL(0x88), MX_COL(0xEB), MX_COL(0x88), MX_COL(0x2E), MX_COL(0xE2), MX_COL(0x0A), MX_COL(0xBE), MX_COL(0x00),
    0x00, 0xF7, 0x53, 0xA4, 0xD6, 35,
};

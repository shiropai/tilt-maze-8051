/* levels.h — 迷宮關卡資料（存在 flash，不佔 RAM）
 *
 * 每一關 LV_SIZE = 22 bytes：
 *   [0..15]  牆壁點陣，格式和 matrix_fb 相同（[y] 是左片第 y 行，[8 + y] 是右片，bit7 = 最左欄）
 *   [16]     起點　格子編號 = (x << 4) | y
 *   [17]     終點　同上
 *   [18..20] 陷阱洞 ×3，沒有的欄位填終點（程式先檢查終點，所以不會誤判）
 *   [21]     時間限制（秒）
 * 關卡圖是用 tools/maze.py 從文字圖產生的，並用 BFS 確認不踩洞也走得到終點。 */
#ifndef LEVELS_H
#define LEVELS_H

#include "stdutils.h"

#define LV_COUNT    5
#define LV_SIZE     22
#define LV_START    16
#define LV_GOAL     17
#define LV_HOLE     18
#define LV_TIME     21

extern __code const uint8_t levels[LV_COUNT * LV_SIZE];

#endif

#!/usr/bin/env python3
"""maze.py — 用文字圖設計迷宮，產生 src/levels.c

用法（在專案根目錄）：python3 tools/maze.py
  1. 檢查每一關：不踩陷阱洞也走得到終點（BFS），否則報錯
  2. 把關卡轉成 8051 用的 22 bytes 格式，覆寫 src/levels.c

圖例：# 牆　. 空地　S 起點　G 終點　H 陷阱洞（每關最多 3 個）
每關 16 欄 × 8 列；第一個數字是時間限制（秒）。
"""
from collections import deque
import os

LEVELS = [
 (60, [
 "S...............",
 "#############...",
 "................",
 "...#############",
 "................",
 "#############...",
 "................",
 "G...............",
 ]),
 (50, [
 "S..#.....#......",
 ".#.#.###.#.####.",
 ".#...#...#....#.",
 ".#####.#####..#.",
 ".....#.....#.##.",
 "####.#.###.#....",
 "...#...#...####.",
 ".#...#...#.....G",
 ]),
 (45, [
 "S...#...........",
 ".##.#.#########.",
 ".#..#.#.......#.",
 ".#.##.#.#####.#.",
 ".#....#.#...#...",
 ".######.#.#.###.",
 "........#.#.H...",
 "#########.#....G",
 ]),
 (40, [
 "S....H..........",
 "..........H.....",
 ".############...",
 ".#..........#.#.",
 ".#.########.#.#.",
 ".#.#......#.#.#.",
 "...#.####.#...#.",
 "####......#####G",
 ]),
 (35, [
 "S.#......#......",
 "..#.####.#.####.",
 "#.#.#..#...#..#.",
 "..#.#H.#####.##.",
 ".##.#.....H...#.",
 ".#..####.#.##.#.",
 ".#.##....#..#H..",
 "...#..#.###.#.#G",
 ]),
]


def parse(rows):
    S = G = None; H = []; walls = set()
    assert len(rows) == 8, "每關要 8 列"
    for y, r in enumerate(rows):
        assert len(r) == 16, f"第 {y} 列不是 16 個字：{r}"
        for x, c in enumerate(r):
            if c == '#': walls.add((x, y))
            elif c == 'S': S = (x, y)
            elif c == 'G': G = (x, y)
            elif c == 'H': H.append((x, y))
    assert S and G and len(H) <= 3
    return S, G, H, walls

def bfs(S, G, blocked):
    q = deque([S]); d = {S: 0}
    while q:
        p = q.popleft()
        if p == G: return d[p]
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            n = (p[0] + dx, p[1] + dy)
            if 0 <= n[0] < 16 and 0 <= n[1] < 8 and n not in blocked and n not in d:
                d[n] = d[p] + 1; q.append(n)
    return None

def cell(p): return (p[0] << 4) | p[1]

out = []
for i, (t, rows) in enumerate(LEVELS):
    S, G, H, W = parse(rows)
    safe = bfs(S, G, W | set(H))
    assert safe is not None, f"第 {i+1} 關：不踩洞走不到終點"
    print(f"第 {i+1} 關：最短路徑 {safe} 步（不踩洞），陷阱洞 {len(H)} 個，時間 {t} 秒")
    fb = [0] * 16
    for (x, y) in W:
        fb[(8 if x >= 8 else 0) + y] |= 0x80 >> (x & 7)
    # 沒用到的陷阱洞欄位填「終點」：程式先檢查終點，所以不會誤判，也不用另外判斷「沒有洞」
    hs = [cell(h) for h in H] + [cell(G)] * (3 - len(H))
    out.append((i, t, rows, fb + [cell(S), cell(G)] + hs + [t]))

here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, "..", "src", "levels.c"), "w", encoding="utf-8") as f:
    f.write("""/* levels.c — 5 關迷宮資料（M2 新增，不是沿用課堂實驗）
 *
 * ⚠ 這個檔案由 tools/maze.py 產生，要改關卡請改 maze.py 裡的文字圖再執行一次。
 * 圖例：# 牆　S 起點　G 終點　H 陷阱洞（每關開始時快閃 2 秒，之後隱藏）
 * 難度：第 1、2 關沒有洞，第 3 關 1 個、第 4 關 2 個、第 5 關 3 個；時間 60 → 35 秒。
 * 格式見 inc/levels.h。 */
#include "levels.h"

__code const uint8_t levels[LV_COUNT * LV_SIZE] = {
""")
    for i, t, rows, data in out:
        f.write(f"    /* 第 {i+1} 關：時間 {t} 秒 */\n")
        for r in rows: f.write(f"    /* {r} */\n")
        f.write("    " + ", ".join(f"0x{b:02X}" for b in data[:16]) + ",\n")
        f.write("    " + ", ".join(f"0x{b:02X}" for b in data[16:21]) + f", {data[21]},\n")
    f.write("};\n")
print("已寫入 src/levels.c")

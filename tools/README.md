# tools/

電腦端工具（Python 3）。

## leaderboard.py — 排行榜（M6）

```bash
pip install pyserial
python tools/leaderboard.py COM3                       # Windows（COM 號碼看裝置管理員）
python tools/leaderboard.py /dev/tty.usbserial-XXXX    # macOS
python tools/leaderboard.py --show                     # 不接板子，只看排行榜
```

- 收到 8051 的 `START` 時問玩家名字；收到 `END C=.. T=....` 時存進 `tools/leaderboard.csv`（不會 commit），印出前 10 名
- 排名：過關數多的在前，一樣多時總時間短的在前
- 在終端機輸入 `s`／`r` 再按 Enter，等於按 INT0／INT1；`q` 離開
- UART 協定見 `docs/SPEC.md` 第 11 節

## maze.py — 關卡產生器

```bash
python3 tools/maze.py
```

用文字畫 5 關迷宮（`#` 牆、`.` 空地、`S` 起點、`G` 終點、`H` 陷阱洞），檢查「不踩洞也走得到終點」，
然後覆寫 `src/levels.c`。改完關卡要再 `make`。

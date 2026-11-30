#!/usr/bin/env python3
"""leaderboard.py — 體感平衡迷宮的電腦端排行榜（M6）

用法：
    pip install pyserial
    python tools/leaderboard.py COM3            # Windows
    python tools/leaderboard.py /dev/tty.usbserial-XXXX   # macOS
    python tools/leaderboard.py --show          # 不接板子，只印出目前的排行榜

8051 透過 UART（9600 8N1）送出一行一行的文字（協定見 docs/SPEC.md）：
    READY                      開機
    START M<模式>              開始一場（模式 0 = EASY、1 = NORMAL、2 = HARD）
    LEVEL <n>                  第 n 關開始
    PAUSE / RESUME
    CLEAR <n> T=<dddd>         過了第 n 關，用了 dddd × 0.1 秒
    HOLE <n> LIFE=<x>          掉洞，剩 x 命
    TIMEUP <n> LIFE=<x>        時間到，剩 x 命
    END C=<過關數> T=<dddd>    這場結束：過了幾關、總時間（0.1 秒）

收到 START 時問玩家名字；收到 END 時把成績存進 tools/leaderboard.csv，再印出前 10 名。
排名規則（規格 Q6）：過關數多的在前；一樣多時，總時間短的在前。

鍵盤指令（在等待時輸入再按 Enter）：s = 開始／暫停（等於按 INT0）、r = 重來本關（等於按 INT1）、q = 離開。
"""
import csv
import datetime
import os
import queue
import sys
import threading

CSV_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "leaderboard.csv")
FIELDS = ["name", "cleared", "time_ds", "mode", "date"]
MODE_NAMES = {"0": "EASY", "1": "NORMAL", "2": "HARD"}


def load():
    if not os.path.exists(CSV_PATH):
        return []
    with open(CSV_PATH, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def save(row):
    new = not os.path.exists(CSV_PATH)
    with open(CSV_PATH, "a", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS)
        if new:
            w.writeheader()
        w.writerow(row)


def ranked(rows):
    return sorted(rows, key=lambda r: (-int(r["cleared"]), int(r["time_ds"])))


def show(highlight=None):
    rows = ranked(load())
    print()
    print("============ 排行榜 TOP 10 ============")
    print(f"{'No':<6}{'Name':<12}{'Clear':>5}{'Time(s)':>10}  {'Mode':<7}Date")
    for i, r in enumerate(rows[:10], 1):
        mark = " ◀" if r is highlight or r == highlight else ""
        t = int(r["time_ds"]) / 10
        print(f"{i:<6}{r['name']:<12}{r['cleared']:>5}{t:>10.1f}  {MODE_NAMES.get(r['mode'], r['mode']):<7}{r['date']}{mark}")
    if not rows:
        print("（還沒有成績）")
    print("=======================================")
    print()


def parse_kv(line, key):
    """從「END C=5 T=0428」這種行取出 key= 後面的數字"""
    for part in line.split():
        if part.startswith(key + "="):
            return part[len(key) + 1:]
    return None


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    if sys.argv[1] == "--show":
        show()
        return

    try:
        import serial  # pyserial
    except ImportError:
        print("請先安裝 pyserial：pip install pyserial")
        sys.exit(1)

    port = serial.Serial(sys.argv[1], 9600, timeout=0.1)
    print(f"已連線 {sys.argv[1]}（9600 8N1）。在板子上按 INT0 或揮手開始，或在這裡輸入 s 再按 Enter。")
    show()

    # 鍵盤輸入放另一個執行緒，主執行緒一直讀 UART
    keys = queue.Queue()

    def read_keys():
        for line in sys.stdin:
            keys.put(line.strip())

    threading.Thread(target=read_keys, daemon=True).start()

    player = "PLAYER"
    mode = "?"
    asking_name = False
    buf = b""
    while True:
        # ---- 鍵盤 ----
        while not keys.empty():
            k = keys.get()
            if asking_name:
                player = (k or "PLAYER")[:10]
                asking_name = False
                print(f"玩家：{player}，加油！")
            elif k == "q":
                port.close()
                return
            elif k in ("s", "p", "r"):
                port.write(k.encode())

        # ---- UART ----
        buf += port.read(64)
        while b"\n" in buf:
            raw, buf = buf.split(b"\n", 1)
            line = raw.decode("ascii", "replace").strip()
            if not line:
                continue
            print(f"[8051] {line}")
            if line.startswith("START"):
                mode = line[-1]
                asking_name = True
                print(f"新的一場（{MODE_NAMES.get(mode, mode)}）。請輸入玩家名字再按 Enter：")
            elif line.startswith("END"):
                cleared = parse_kv(line, "C")
                t = parse_kv(line, "T")
                if cleared is None or t is None:
                    print("（END 格式不對，這場不記錄）")
                    continue
                row = {
                    "name": player,
                    "cleared": str(int(cleared)),
                    "time_ds": str(int(t)),
                    "mode": mode,
                    "date": datetime.date.today().isoformat(),
                }
                save(row)
                print(f"{player}：過了 {row['cleared']} 關，總時間 {int(t) / 10:.1f} 秒，已存檔。")
                show(row)


if __name__ == "__main__":
    main()

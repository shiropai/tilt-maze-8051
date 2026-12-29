# test/：C 參考版與 8051 模擬器

燒進晶片的是 `src/game.asm`（組合語言）。這個資料夾放的是**在電腦上驗證遊戲邏輯**用的東西，不會燒進晶片。

| 檔案 | 用途 |
|---|---|
| `ref/main_ref.c` | 遊戲的 C 參考版，邏輯和 `game.asm` 一樣。看不懂組語時對照這份。C 版加驅動約 5.1 KB，放不進 4 KB |
| `sim/sim.c` | 8051 模擬器 + 虛擬硬體（MPU6050、OLED、MAX7219 ×2、MCP3202、按鍵、UART、LED、蜂鳴器），還有「自動駕駛」會自己傾斜板子走迷宮 |
| `sim/emu/` | 8051 指令模擬核心（MIT 授權的 emu8051，修正了中斷旗標與堆疊在 0x80 以上的問題） |
| `scenarios/*.txt` | 測試情境：幾秒時按哪個鍵、轉旋鈕、揮手、送 UART 字元 |

## 怎麼跑

```bash
make sim        # 編譯模擬器，跑 full_run、events、timeup、orient 四個情境；有錯誤會失敗
make ref        # 把 C 參考版編成 ref.hex（8 KB / 256 B RAM，只能在模擬器上跑）
RAM256=1 obj/sim ref.hex obj/ref/main_ref.map test/scenarios/full_run.txt 135   # 用模擬器跑 C 版
```

輸出：`STATE`（狀態改變）、`OLED`（畫面穩定後的內容）、`UART`、`SNAP`（點矩陣、LED 快照），
`CHECK`（方向檢查通過）、`ERR`（錯誤）。
最後一行 `STAT` 有堆疊最深到哪裡（`SP 最大`）和錯誤數；`遊戲中 frame 間隔` 平均要是 20 ms（OLED 更新太多字時會變長）。
遊戲中每秒自動檢查 OLED 的 `LEFT` 和程式的 `tleft` 一致。
⚠ C 參考版的 OLED 還是 2026-12-29 之前的簡單畫面，遊戲邏輯不變。

## 情境

| 情境 | 測什麼 | 2026-12-29 結果（組語版） |
|---|---|---|
| `full_run.txt` | 自動駕駛 5 關全破 | `END C=5 T=0429`（C 版 0427） |
| `events.txt` | 旋鈕選模式、INT1 選關、揮手開始、INT0／`p` 暫停繼續、INT1 重來、掉洞 3 次 Game Over、`s` 回標題 | 全部通過 |
| `timeup.txt` | 第 5 關不動，35 秒後時間到扣命 | 通過（34.94 秒） |
| `orient.txt` | **硬體方向**：5 關點矩陣畫面和地圖一致（`CHECKMAP`）、往右／下／左／上傾斜球往對的方向（`EXPECT`）、OLED 方向設定和課堂範例一樣並存圖（`OLED`） | 全部通過，組語版和 C 版相同 |

⚠ 模擬器的 MPU6050、IR、按鍵都是理想化的，**通過模擬不代表實機一定正常**（例如按鍵彈跳、I2C 時序、感測器雜訊）。

## 模擬的硬體方向（2026-11-30，照課堂範例）

模擬器的點矩陣、OLED、MPU6050 是照課堂範例的接法模擬的，所以「模擬器上方向對」= 「接法和課堂一樣時，實機方向對」：

- **點矩陣**（Module2 matrix）：MAX7219 的 digit 1..8 = 由左到右的 8 欄；近端那片（DIN 接 8051）在左；bit0 在最上面（講義 Topic 2 p.12「Displaying Hi」）
- **OLED**（Module3）：SSD1305（講義 Topic 3），132 欄 RAM 只看得到第 2～129 欄；初始化要送 A1 + C8（和課堂一樣）字才是正的
- **MPU6050**（Module3 OLED_MPU6050 練習）：畫面往右 = −Y 軸、畫面往下 = +X 軸。情境檔用 `TX`／`TY` 描述「板子往哪邊放低」，模擬器自己換算成兩個軸的讀值

| 情境指令 | 意思 |
|---|---|
| `TX n` / `TY n` | 板子往右（n > 0）／往下（n > 0）放低，n 是加速度高位元組（1g ≈ 64） |
| `CHECKMAP` | 點矩陣上看到的畫面要和 `scenarios/levels.txt`（`tools/maze.py` 產生）的本關地圖一樣 |
| `EXPECT x0 x1 y0 y1` | 球的格子在這個範圍，而且點矩陣上在閃的點就是那一格 |
| `OLED 名字` | 檢查 OLED 方向設定、沒寫到看不到的欄，畫面存成 `obj/oled_名字.pgm` |

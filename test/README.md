# test/：C 參考版與 8051 模擬器

燒進晶片的是 `src/game.asm`（組合語言）。這個資料夾放的是**在電腦上驗證遊戲邏輯**用的東西，不會燒進晶片。

| 檔案 | 用途 |
|---|---|
| `ref/main_ref.c` | 遊戲的 C 參考版，邏輯和 `game.asm` 一樣。看不懂組語時對照這份。C 版加驅動約 4.3 KB，放不進 4 KB |
| `sim/sim.c` | 8051 模擬器 + 虛擬硬體（MPU6050、OLED、MAX7219 ×3、MCP3202、按鍵、UART、LED、蜂鳴器），還有「自動駕駛」會自己傾斜板子走迷宮 |
| `sim/emu/` | 8051 指令模擬核心（MIT 授權的 emu8051，修正了中斷旗標與堆疊在 0x80 以上的問題） |
| `scenarios/*.txt` | 測試情境：幾秒時按哪個鍵、轉旋鈕、揮手、送 UART 字元 |

## 怎麼跑

```bash
make sim        # 編譯模擬器，跑 full_run、events、timeup 三個情境；有錯誤會失敗
make ref        # 把 C 參考版編成 ref.hex（8 KB / 256 B RAM，只能在模擬器上跑）
RAM256=1 obj/sim ref.hex obj/ref/main_ref.map test/scenarios/full_run.txt 135   # 用模擬器跑 C 版
```

輸出：`STATE`（狀態改變）、`OLED`（畫面穩定後的內容）、`UART`、`SNAP`（點矩陣、七段、LED 快照），
最後一行 `STAT` 有堆疊最深到哪裡（`SP 最大`）和錯誤數。環境變數 `SEG=1` 會印出每次七段的變化。

## 情境

| 情境 | 測什麼 | 2026-11-30 結果（組語版） |
|---|---|---|
| `full_run.txt` | 自動駕駛 5 關全破 | `END C=5 T=0428`，和 C 版相同 |
| `events.txt` | 旋鈕選模式、INT1 選關、揮手開始、INT0／`p` 暫停繼續、INT1 重來、掉洞 3 次 Game Over、`s` 回標題 | 全部通過 |
| `timeup.txt` | 第 5 關不動，35 秒後時間到扣命 | 通過（34.94 秒） |

⚠ 模擬器的 MPU6050、IR、按鍵都是理想化的，**通過模擬不代表實機一定正常**（例如按鍵彈跳、I2C 時序、感測器雜訊）。

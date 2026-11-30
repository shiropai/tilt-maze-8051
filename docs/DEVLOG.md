# DEVLOG：開發日誌

> **Claude Code 寫，聊天端 Claude 讀。** 新的紀錄加在最上面，舊紀錄不要改。
> 聊天端 Claude 會根據這裡的內容給建議，所以請寫清楚「為什麼」和「卡在哪」。

## 日誌格式（複製這段）

```markdown
### YYYY-MM-DD HH:MM　[M?] 一句話標題
- **做了什麼**：
- **改了哪些檔案**：
- **編譯結果**：成功／失敗；程式碼 ____ bytes；Stack starts at 0x__
- **實機測試**：未測／已測（使用者回報：……）
- **遇到的問題**：
- **需要使用者或聊天端 Claude 決定的事**：
- **下一步**：
- **commit**：
```

---

### 2026-11-30 09:50　[M2～M7] 遊戲完成（組合語言版），ROM 4043 / 4096，模擬器全部通過
- **做了什麼**：
  - 先寫完整規格 `docs/SPEC.md`，用 7 題選擇題讓使用者確認（Q1～Q7 全選推薦：5 關、陷阱洞開局快閃 2 秒後隱藏、3 命同關重來、旋鈕選三段模式、INT1 標題選關／遊戲中重來、排行榜過關數優先再比時間、熱感應必做／自訂迷宮看空間）
  - M2～M5 先用 C 寫（`test/ref/main_ref.c`），但 **C 版遊戲 3.2 KB + 驅動 1.9 KB ≈ 5.1 KB**，砍了一輪也放不進 4 KB（`--opt-code-size` 等編譯選項沒有幫助）。請使用者選，使用者選「**遊戲核心改用組合語言、驅動維持 C**」
  - 照 C 版逐段改寫成 `src/game.asm`（約 1200 行，每段註解對應 C 版）。`main.c` 只剩硬體初始化，然後呼叫 `game()`
  - 為了塞進 4 KB、讓堆疊夠用，驅動也瘦身（見下面「改了哪些檔案」）
  - M6 `tools/leaderboard.py`；M7 熱感應 LED（自訂迷宮放不下，沒做）
  - 寫了一個 8051 模擬器（`test/sim`，emu8051 核心 + 虛擬 MPU6050／OLED／MAX7219／MCP3202／按鍵／UART + 會自己走迷宮的自動駕駛），C 版和組語版跑同一組情境
  - 新增 `docs/WIRING.md`（使用者要求：每隻腳一行，例如 `P2.0 -- CLK(7219 點矩陣，第 1 片)`）
  - 處理 HANDOFF 第二批（見 HANDOFF 的勾選）；打 tag `m1-hwtest` 標在 5b4ba7a，學校仍可以燒 M1 測試版
- **改了哪些檔案**：
  - 新增：`src/game.asm`、`src/levels.c`、`inc/levels.h`、`tools/maze.py`、`tools/leaderboard.py`、`test/`（`ref/main_ref.c`、`sim/`、`scenarios/`、`README.md`）、`docs/SPEC.md`、`docs/WIRING.md`
  - `src/main.c`：改成只做初始化
  - `src/sys.c`：**去彈跳修正**（見「遇到的問題」）；UART 接收從 8 bytes 環形緩衝區改成只留最後一個字元（省 9 bytes RAM），刪掉 `uart_available`、`uart_puts`、`pow10_tbl`；`sub_ms` 併進 `pwm_phase`；`led_set`、`buzzer_beep` 拿掉範圍檢查（呼叫端保證）
  - `src/max7219.c`：初始化改查表；刪掉 `matrix_set_pixel`、`seg_show_uint`（七段數字改由 `game.asm` 和 OLED、UART 共用同一段取位數程式）
  - `src/oled_i2c.c`：刪掉 `OLED_DisplayString`、`OLED_DisplayUInt`（文字改由 `game.asm` 的字串樣板輸出）
  - `inc/font.h`：字型改成遊戲用到的 34 個字（加 C G N U V，拿掉 - X），註明上限 51 字
  - `inc/board.h`：新增 `IR_WAVE_DELTA`（揮手門檻）
  - `makefile`：`.asm` 組譯規則、`make ref`、`make sim`
  - 文件：`SPEC.md` 定稿、`SCHOOL_TEST.md` 加第 3 步遊戲測試、`PROJECT_CONTEXT.md` 第 4、6、8 節、`README.md`、`tools/README.md`
- **編譯結果**：成功、0 警告（SDCC 4.2.0）；**ROM 4043 / 4096 bytes**（剩 53）；**Stack starts at 0x53**（45 bytes）
  - 組成：驅動 C 1617、遊戲 asm 2179、關卡 110、啟動碼 137
- **模擬器測試**（`make sim`，128 B RAM 設定）：
  | 情境 | 結果 |
  |---|---|
  | `full_run`：自動駕駛 5 關全破 | `END C=5 T=0428`，和 C 參考版完全相同；七段倒數、OLED 文字、UART 訊息都對 |
  | `events`：旋鈕選 HARD、INT1 選第 3 關、揮手開始、INT0 暫停／繼續、UART `p` 暫停／繼續、INT1 重來（不扣命）、掉洞 3 次 → GAME OVER、UART `s` 回標題 | 全部通過 |
  | `timeup`：第 5 關不動 | 34.94 秒後 `TIMEUP 5 LIFE=2`，同關重來 |
  - 堆疊最深到 0x6B（上限 0x7F，還有 20 bytes 餘裕），沒有錯誤
  - `leaderboard.py` 用虛擬序列埠（pty）測過：START → 問名字 → END → 存檔、排名正確；終端機輸入 `s` 會送到 8051
- **實機測試**：未測。**全部只編譯過＋模擬器測過**。模擬器的感測器、按鍵都是理想化的，實機要特別看：MPU6050 方向、點矩陣左右、球的手感、IR 揮手門檻、按鍵彈跳、蜂鳴器有源或無源
- **遇到的問題**：
  - **M1 的按鍵去彈跳有 bug**：`last_int0_ms` 只存 `ms` 的低 8 位，ms 每 256 ms 繞一圈，過一陣子再按時差值變成亂數，**約六成的按鍵會被當成彈跳而漏掉**（模擬器測出來的）。改成倒數計數器（按下後 150 ms 內不算）
  - `IR_WAVE_DELTA` 原本寫 400，但比較的是讀值的高 8 位（0～255），永遠不會成立 → 改成 25（≈ 原始讀值 400）
  - C 版在 128 B RAM 時堆疊被放到 0x0E、只有 18 bytes，會壓到位元變數；組語版 RAM 用得少，加上 UART 緩衝區縮小，堆疊回到 0x53 之後
  - SDCC 的 asxxxx：區域標籤 `1$` 不能跨過一般標籤、`sjmp` 只能跳 ±127，改了幾個名字和跳躍指令
- **需要使用者或聊天端 Claude 決定的事**：
  - flash 只剩 53 bytes，**自訂迷宮（M7）放不下**。要做的話：換 AT89S52（8 KB），或拿掉別的功能（例如 CLEAR 的閃爍、部分音效）
  - 揮手門檻、MPU6050 方向、點矩陣左右都要實機測完再調 `board.h`
  - 遊戲中的 UART 輸出、OLED 寫字會卡住主迴圈幾十 ms（OLED 一個字約 2 ms），模擬器上看不出卡頓，實機請注意手感
- **下一步**：使用者到學校先燒 `m1-hwtest`（SCHOOL_TEST 第 2 步），再燒遊戲版跑第 3 步；結果回報後修正
- **commit**：87f06ee（關卡）、3e42ee3（遊戲本體 + 驅動）、92ba71a（模擬器）、1f757a7（排行榜）；文件見本次 commit

---

### 2026-11-20 23:30　[M1] 縮減 flash：4619 → 3585 bytes，可以放進 AT89S51
- **做了什麼**：使用者確認晶片是 **AT89S51（4 KB flash、128 B RAM）**，原本的程式放不下，所以依照使用者（聊天端 Claude）的清單逐項縮減。每一步都重新 `make` 並各自 commit：

  | 步驟 | ROM（bytes） | 減少 | commit |
  |---|---:|---:|---|
  | 起點（SDCC 4.6.0；聊天端用 4.2.0 量到 4653） | 4619 | | |
  | 1. 刪除沒用到的函式：`readMPU6050_AccelData`、`readMPU6050_GyroData`、`resetMPU6050`、`read16`、`matrix_set_intensity`、`uart_put_int`、`uart_put_uint`、`oledSendData`（都先用 grep 確認沒有被呼叫） | 4076 | −543 | d30483f |
  | 2. `seg_show_uint` 的 `%`、`/` 改成「10 的次方表一直減」，七段和 OLED 共用 `pow10_tbl`（`sys.c`），不再連結 `_divuint`、`_moduint` | 3933 | −143 | e53daf6 |
  | 3. `uart_puts`、`OLED_DisplayString` 參數改成 `__code const char *`，不再連結 `_gptrget` | 3840 | −93 | 114c63d |
  | 4. `OLED_Init`、`MPU6050_INIT` 改成 `__code` 指令表 + 迴圈（送出的指令、順序、延遲都和原本相同） | 3721 | −119 | 326499c |
  | 5. 字型只保留 M1 用到的 31 個字（44 → 31 字），`font_index` 改成在 `FONT_CHARS` 字串裡找位置；字型 ×5 改成 `(i<<2)+i` 的 8 位元運算 | 3585 | −136 | 0d9c72b |
  | 6. makefile 加 `--code-size 4096 --iram-size 128`：超過容量時 `make` 會失敗（實際試過 `--code-size 3000`，連結器回報 Insufficient ROM、exit 1） | 3585 | 0 | 7d8dea4 |

  - 第 1 步中，`readMPU6050_*Data` 的 `int *buffer` 指標參數是 `_gptrput` 的來源，刪掉之後它也跟著消失
  - 「`font_index*5` 會連結 `_mulint`」這點查證後**不成立**：SDCC 已經自動用硬體 `mul ab`，沒有連結 `_mulint`。仍然改成 shift 寫法，因為字型表縮小後索引可以用 8 位元
  - 現在連結的函式庫只剩 SDCC 啟動碼（crt*，93 bytes），沒有任何算術或指標函式庫
  - `PROJECT_CONTEXT.md` 第 7 節新增 **Flash 預算**：驅動合計 2030 bytes，遊戲程式可用 2066 bytes，依里程碑分配並保留 236 bytes 餘裕；也列出避免連結函式庫的寫法
  - 為了能逐步量測，在 Mac 上用 Homebrew 安裝了 **SDCC 4.6.0**（燒錄仍在學校）
- **改了哪些檔案**：`src/mpu6050.c`、`src/max7219.c`、`src/sys.c`、`src/oled_i2c.c`、`inc/mpu6050.h`、`inc/max7219.h`、`inc/sys.h`、`inc/oled_i2c.h`、`inc/font.h`、`inc/board.h`（只改註解）、`makefile`、`docs/PROJECT_CONTEXT.md`（第 5、6、7、8 節）、`docs/SCHOOL_TEST.md`、`docs/HANDOFF.md`
- **編譯結果**：成功、0 警告；**ROM 3585 / 4096 bytes**；Stack starts at **0x51**（堆疊剩 47 bytes）
- **實機測試**：未測。**所有修改都只編譯過**，下列行為需要實機確認：
  - OLED 初始化（改成查表）、MPU6050 初始化（改成查表）
  - OLED 字型：`TILT MAZE`、`M1 HW TEST`、`AX:`、`AY:`、`POT:`、`IR:`、`HOLD FLAT...` 都要正常顯示
  - 七段的數字（改成減法取位數）：右 4 位秒數、左 4 位旋鈕值
- **行為上的小改變**：
  - OLED 不再自動把小寫轉大寫，也不再忽略 `\n`。不在 `FONT_CHARS` 裡的字（含小寫）都顯示成空白
  - `uart_puts`、`OLED_DisplayString` 只能傳字串常數，不能傳 RAM 陣列（M7 從 UART 收到的資料若要顯示，要另外寫逐字輸出）
- **遇到的問題**：無
- **需要使用者或聊天端 Claude 決定的事**：
  - 遊戲只剩約 2 KB，M2 起每個里程碑請依照第 7 節的預算規劃；超過時可以先做預算表最後列出的再縮減項目
  - `uart_put_uint` 已刪除，M6 要再加回來（已計入預算）
  - 新增 OLED 文字時記得在 `font.h` 補字（每字 5 bytes）
- **下一步**：使用者燒錄 M1，照 `docs/SCHOOL_TEST.md` 第 2 步測試
- **commit**：d30483f、e53daf6、114c63d、326499c、0d9c72b、7d8dea4；文件更新見本次 commit

---

### 2026-11-20 22:15　[M0] 新增學校測試單 SCHOOL_TEST.md
- **做了什麼**：
  - 使用者說明：**編譯、燒錄、實機測試全部在學校電腦上做**，Mac 不裝 SDCC。所以 Claude Code 之後**無法自己編譯**，每次改程式都只能「靜態檢查」，`make` / `make size` 的結果要靠使用者從學校回報
  - 新增 `docs/SCHOOL_TEST.md`：第 0 步編譯並記錄 Stack starts at、程式大小；第 1 步硬體待確認事項（晶片、晶振、七段位數、蜂鳴器……附判斷方法）；第 2 步 M1 測試 15 項，每項附預期結果
  - 核對 `main.c` 後修正 HANDOFF 測試清單的一處描述：`buzzer_beep(half_period, ms)` 第一個參數是**音高**（1 = 2 kHz、2 = 1 kHz、4 = 500 Hz），不是響幾聲。所以開機是響一聲中音，暫停是一聲低音，INT1 是一聲高音
  - 補充說明：如果七段只有 4 位，左 4 位的 POT 讀值不會顯示
  - `PROJECT_CONTEXT.md` 第 5 節加註開發環境；第 8 節更新 M0 狀態；README 加上測試單連結
- **改了哪些檔案**：`docs/SCHOOL_TEST.md`（新）、`docs/PROJECT_CONTEXT.md`、`docs/HANDOFF.md`、`README.md`
- **編譯結果**：未編譯（本機沒有 SDCC；程式碼沒有改動）
- **實機測試**：未測，等使用者到學校
- **遇到的問題**：CLAUDE.md 規定收工前 `make` 要成功，但本機無法編譯。**建議聊天端 Claude 考慮**：要不要調整規則，或請使用者在 Mac 安裝 SDCC 只用來檢查編譯和 RAM（燒錄仍在學校做），這樣 M2 之後改程式比較不會帶著編譯錯誤去學校
- **需要使用者或聊天端 Claude 決定的事**：同上；以及等學校回報第 1 步（晶片型號最重要）
- **下一步**：使用者在學校填完 `SCHOOL_TEST.md` → Claude Code 依結果改 `board.h`、修 M1
- **commit**：見本次 commit

---

### 2026-11-20 22:00　[M0] git 初始化、建立 GitHub repo
- **做了什麼**：
  - 讀完 CLAUDE.md 與 docs/，向使用者確認進度
  - `git init`（分支 `main`），第一次 commit `[M0] 專案骨架`，內容就是聊天端 Claude 交付的版本，沒有修改
  - 用 `gh repo create` 建立 **public** repo：https://github.com/shiropai/tilt-maze-8051 ，並 push
- **改了哪些檔案**：只有 `docs/DEVLOG.md`、`docs/HANDOFF.md`
- **編譯結果**：**未編譯**。使用者的 Mac 還沒有 SDCC（已請使用者執行 `brew install sdcc`）
- **實機測試**：未測
- **遇到的問題**：無
- **需要使用者或聊天端 Claude 決定的事**：
  - repo 名稱使用者沒有指定，暫用資料夾名稱 `tilt-maze-8051`
  - `PROJECT_CONTEXT.md` 第 5 節的待確認事項都已經問過使用者，但**還沒有回覆**：晶片型號（最重要，4 KB flash 會放不下）、晶振、點矩陣 CS 與左右順序、七段位數、蜂鳴器有源或無源、按鍵腳位、燒錄方式。`board.h` 維持原本的假設值
- **下一步**：等 SDCC 裝好後執行 `make` 和 `make size` 確認可以編譯 → 收到使用者回覆後更新 `board.h` → M1 實機測試
- **commit**：8f0ce03（骨架），本筆日誌見下一個 commit

---

### 2026-11-20 21:40　[M0] 專案骨架建立（由聊天端 Claude 建立）
- **做了什麼**：
  - 從課堂實驗整理出驅動程式：I2C、MPU6050、OLED（擴充 A~Z 字型、改成 burst 寫入）、MAX7219（點矩陣 ×2 + 七段，共用匯流排）、MCP3202 ADC、組語 delay
  - 新增 `sys.c`：Timer0 250 us 時基、LED 軟體 PWM、蜂鳴器音調、INT0/INT1 去彈跳、UART 收發
  - 寫好 M1 硬體整合測試版 `main.c`（球隨傾斜滾動，所有硬體同時運作）
  - 所有腳位集中在 `inc/board.h`
- **改了哪些檔案**：全部新建
- **編譯結果**：SDCC 4.2.0 編譯成功、無警告；程式碼 4653 bytes；Stack starts at 0x52（128 bytes RAM 時堆疊剩 46 bytes）
- **實機測試**：未測
- **遇到的問題**：第一版 RAM 超出 37 bytes。解法：拿掉指標參數、陣列改索引、MPU6050 讀取不用暫存陣列、UART RX 緩衝改 8 bytes
- **需要使用者決定的事**：見 `PROJECT_CONTEXT.md` 第 5 節（晶片型號、晶振、點矩陣 CS 腳位……）
- **下一步**：Claude Code 接手 `HANDOFF.md` 的第一批待辦
- **commit**：尚未 commit（資料夾交給 Claude Code 後由它 git init 並做第一次 commit）

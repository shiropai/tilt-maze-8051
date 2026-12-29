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

### 2026-12-30 00:35　[M4] 拿掉七段的版本實機測試：使用者回報「v3是正常的」
- **做了什麼**：使用者燒錄 TiltMaze_v3（b88b404 的 `main.hex`），回報正常。程式沒有再改
- **改了哪些檔案**：只有 `docs/DEVLOG.md`
- **編譯結果**：程式沒變；ROM 3986 / 4096；Stack starts at 0x51
- **實機測試**：已測。使用者原話：「v3是正常的」。沒有逐項回報（球順不順、5 關全破、排行榜等）
- **遇到的問題**：燒錄前一度偵測不到晶片。虛擬機紀錄顯示 USB 轉 TTL 先佔了燒錄器原本的埠；請使用者先只插燒錄器，之後回報沒問題
- **需要使用者或聊天端 Claude 決定的事**：PR #2 要不要合併進 `main`
- **下一步**：M8 報告素材
- **commit**：見本次 `[M4] 記錄 v3 實機測試結果`

---

### 2026-12-29 17:50　[M4] 拿掉七段顯示器，倒數和更多資訊改到 OLED
- **做了什麼**：使用者要求「去掉七段顯示器的功能，然後讓 OLED 顯示多一點東西」（規格變更）
  - 刪掉七段的驅動、畫面和腳位 `CS_SEG`（P2_4 空出來），釋放 235 bytes
  - OLED 新畫面：標題多了時間限制和按鍵提示；遊戲中顯示關卡 `1/5`、模式、命、`LEFT`（倒數）、`USED`（本關已用）、`TOTAL`（總時間）、狀態、按鍵提示；結果畫面多了命和模式。字型加 `B`、`/`
  - `LEFT` 和 `USED` 每 0.1 秒各更新一次，分在不同 frame。更新 5 個字約 22 ms，比一個 frame（20 ms）久，一開始讓遊戲慢了約 23%；主迴圈改成「只晚一點時，下一個 frame 提早補回來」後，平均回到 20.0 ms
  - 字串樣板的游標碼改成 `0x80 | 欄 | 行`（欄以 8 點為單位），換行碼從 10 改成 11；UART 送出的內容不變
- **改了哪些檔案**：`src/game.asm`、`src/max7219.c`、`inc/max7219.h`、`inc/board.h`、`inc/font.h`、`test/`、`docs/`、`README.md`
- **編譯結果**：成功、0 警告；ROM 3986 / 4096（剩 110）；Stack starts at 0x51
- **模擬器測試**：四個情境 0 錯誤；full_run `END C=5 T=0429`（上一版 0428）；frame 平均 20.0 ms、最長 43 ms。模擬器新增兩項檢查：OLED 的倒數和程式變數一致、frame 間隔統計
- **實機測試**：未測
- **遇到的問題**：遊戲中每 5 個 frame 有 2 個會比較長（最長約 43 ms），模擬器上看不出影響，實機要看球會不會一頓一頓
- **需要使用者或聊天端 Claude 決定的事**：無
- **下一步**：使用者燒新的 `main.hex` 實測；七段的線可以全部拔掉
- **commit**：見本次 `[M4] 拿掉七段顯示器，OLED 顯示倒數和更多資訊`

---

### 2026-12-28 15:25　[M2~M6] 第一次實機測試：使用者回報「全部都正常了」
- **做了什麼**：使用者照 `WIRING.md` 接線，用自己的 Windows 11 Arm 虛擬機燒錄遊戲版（a01e4f5）。過程中覺得點矩陣方向怪怪的，之後回報全部正常（程式沒有再改）
- **改了哪些檔案**：只有 `docs/PROJECT_CONTEXT.md`、`docs/DEVLOG.md`
- **編譯結果**：程式沒變；ROM 4038 / 4096；Stack starts at 0x53
- **實機測試**：已測。使用者原話：「七段顯示器沒有問題」、「全部都正常了」。**沒有逐項回報**：5 關全破、陷阱洞、暫停、IR 揮手、旋鈕選模式、排行榜程式，demo 前建議各試一次
- **遇到的問題**：無。使用者說少一組線；七段有接，其他元件有沒有全部接上沒有回報
- **需要使用者或聊天端 Claude 決定的事**：PR #1 要不要合併進 `main`；用的是 `main.hex` 還是 `main_7seg.hex` 還不知道
- **下一步**：demo 前走一次 SCHOOL_TEST 第 3 步；M8 報告素材
- **commit**：見本次 `[M2~M6] 記錄第一次實機測試結果`

---

### 2026-12-28 14:55　[M2] 依實際板子照片修正 MPU6050 上下方向，新增 MPU_LAYOUT
- **做了什麼**：使用者傳來 IR sensor、ADC、七段、點矩陣、MPU、OLED 的照片，要照板子印字的接線表
  - 從 MPU 模組上印的箭頭看出：OLED 字是正的時候，**X 箭頭朝畫面下方、Y 箭頭朝右**。放低的軸讀負值，所以往下滾 = −X。原本 `TILT_Y_SIGN = +1` 是錯的，實機會上下相反 → 改成 −1
  - 原因：課堂 Module3 練習的 `ay = accel_data[0]` 是「往上為正」（移動的部分留白給學生寫），2026-11-30 比對時誤當成往下為正；模擬器用了同一個錯誤假設，所以沒抓到
  - 新增 `MPU_LAYOUT`：0 = 點矩陣和 OLED 同方向（預設）、1 = 點矩陣和七段同方向。OLED 在麵包板上是橫的，和七段差 90 度，兩種擺法球的方向不同
  - `WIRING.md` 補上板子實際印的字（SCK／SDI／SDO／ADC、AIN）和不用接的腳
- **改了哪些檔案**：`inc/board.h`、`test/sim/sim.c`、`docs/WIRING.md`、`docs/SPEC.md`、`docs/DEVLOG.md`
- **編譯結果**：成功、0 警告；ROM 4038 / 4096；Stack starts at 0x53
- **模擬器測試**：舊版在修正後的模型上 orient 有 3 個錯誤（重現問題）；新版兩種 `MPU_LAYOUT` 的 orient、events、timeup、full_run 都是 0 錯誤
- **實機測試**：未測。使用者正在接線；虛擬機的燒錄環境已可用（偵測得到晶片）
- **需要使用者或聊天端 Claude 決定的事**：點矩陣要跟 OLED 還是七段同方向（各給了一個 hex）
- **下一步**：實機燒錄，先看點矩陣方向和傾斜方向（SCHOOL_TEST 3-0）
- **commit**：見本次 `[M2] 依板子照片修正 MPU6050 上下方向`

---

### 2026-11-30 17:20　[M2] 用 eeclass 講義再比對一次：點矩陣上下確認、OLED 晶片是 SSD1305
- **做了什麼**：使用者在 Claude 桌面 app 的內建瀏覽器開了 eeclass「微處理機系統」的上課教材，逐份讀講義和程式比對（只讀，沒有在網站上操作）
  - **Topic 2（MAX7219）**：第 12 頁「Displaying "Hi"」表格把 **LSB 畫在最上面一行**，0xFA 那兩欄是「i」、點在上面 → 確認 `MATRIX_BIT0_IS_TOP = 1`，上一筆「上下是推測」的疑點解決。第 16 頁：串接時先送的資料到最遠那片 → 和 `matrix_write_both` 一致。`sendbyte` 先送 MSB、先送位址再送資料 → 和驅動一致
  - **Topic 3（I2C、OLED、MPU6050）**：OLED 晶片是 **SSD1305**（不是 SH1106），132×64 RAM、第 14 頁寫「Pixels 2 to 129 are displayed」、bit0 在每個 page 的最上面、A0/A1 C0/C8 翻轉、位址 0x78 → 程式的 +2 偏移、A1+C8、字型方向都對。範例照片 AZ ≈ 17446（±2g 時 1g ≈ 16384）→ 只讀高位元組時 1g ≈ 64，和程式一致
  - **Topic 5（UART）**：講義用 SMOD = 1、TH1 = 250；程式用 SMOD = 0、TH1 = 0xFD，兩者在 11.0592 MHz 都是 9600 bps，不用改
  - **Topic 7（IR、MCP3202）**：手越近電壓越高；遊戲的揮手判斷取差值的絕對值，方向不影響。MCP3202 的 3 個 byte 傳輸方式和驅動一致
  - **Topic 1、10**：LED 在 P1、低電位亮（一致）；P1.5～P1.7 也是 ISP 燒錄腳，LED 本來就在 P1，不影響
  - **接線差異（不是錯誤）**：Topic 2 七段實驗是 `LOAD = P2_1`、`DIN = P2_2`，本專題照 IR 實驗用 `DIN = P2_1`、`CS = P2_4`。寫進 `WIRING.md` 提醒要照接線表接
  - Topic 9（外部中斷、PWM）的附件是 60 MB 的 pptx，瀏覽器沒辦法直接看，這次沒有比對
- **改了哪些檔案**：只改註解和文件：`inc/board.h`、`inc/oled_i2c.h`、`src/oled_i2c.c`、`test/sim/sim.c`（SH1106 → SSD1305）、`docs/WIRING.md`、`docs/SCHOOL_TEST.md`、`docs/SPEC.md`、`test/README.md`
- **編譯結果**：成功、0 警告；4038 / 4096；Stack 0x53；`main.hex` 和上一版完全相同（程式沒變）
- **模擬器測試**：`make sim` 四個情境全部通過（`END C=5 T=0428`、orient 13 項檢查）
- **實機測試**：未測
- **需要使用者或聊天端 Claude 決定的事**：無。實機照 `SCHOOL_TEST.md` 3-0 檢查方向
- **commit**：見本次 `[M2] 依 eeclass 講義確認點矩陣上下與 OLED 晶片`

### 2026-11-30 13:10　[M2] 依課堂範例修正點矩陣與 MPU6050 方向，模擬器加入硬體方向測試
- **做了什麼**：使用者要求「重點測試硬體方向（點矩陣、OLED 等有方向性的 slave），參考 Google Drive 的課堂程式」
  - 讀課堂範例：Module2 matrix（`main.c`、`write7219.c`、`header7219.h`）、Module3 OLED、Module3 OLED_MPU6050 練習 `main.c`
  - 逐項比對初始化、腳位、寫入順序，找到 **2 個方向問題並修正**：
    1. **點矩陣行列對調**：課堂範例 `Writesingle7219(1, i, hi[...])` 的 digit i 是由左到右的第 i **欄**，一個 byte 是一欄的 8 個點。我們 M1 以來都當成「digit = 行」，實機會看到迷宮轉 90 度。`matrix_fb` 改成一個 byte 一欄（`fb[x]`），關卡資料、`game.asm` 的 `px_sel`、`max7219.c` 的 `matrix_flush` 一起改
    2. **MPU6050 X、Y 軸對調**：練習程式是 `ax = -accel_data[1]; ay = accel_data[0];`（畫面右 = −Y、畫面下 = +X）。M1 寫成 X→右、Y→下，實機上往右傾球會往上下跑。`board.h` 新增 `TILT_X_AXIS`／`TILT_Y_AXIS`，`game.asm` 改查表 `tilt_reg`
  - 一致的部分：OLED 初始化序列、A1 + C8 方向、SH1106 的 +2 欄偏移都和課堂一樣；字型 34 個字逐一畫出來看過都是正的；近端那片點矩陣在左邊（`MATRIX_NEAR_IS_LEFT = 1`）和範例一樣
  - **模擬器改成照課堂接法模擬硬體**（以前是照我們自己的假設，所以抓不到方向錯）：點矩陣 digit = 欄、MPU6050 依「板子往哪邊放低」換算兩軸讀值、OLED 照 SH1106 132 欄模擬
  - 新情境 `test/scenarios/orient.txt`（加進 `make sim`）：
    - `CHECKMAP`：5 關點矩陣「實際看到的畫面」和 `tools/maze.py` 的文字地圖逐點比對
    - `EXPECT`：板子往右、下、左、上放低，球的格子和點矩陣上「在閃的點」都要往對的方向
    - `OLED`：方向設定要和課堂一樣、不能寫到看不到的欄，畫面存成圖（`docs/img/oled_sim.png`）
  - `test/ref/main_ref.c`（C 參考版）同步改成新格式
- **改了哪些檔案**：`inc/board.h`（點矩陣 3 個方向設定、MPU 軸設定）、`inc/max7219.h`（`MX_ROWBIT`、`MX_COL`）、`src/max7219.c`、`src/main.c`（`tilt_reg`、`tilt_neg`、`row_bit` 常數表給組語讀）、`src/game.asm`、`tools/maze.py`、`src/levels.c`（重新產生）、`inc/levels.h`、`test/sim/sim.c`、`test/ref/main_ref.c`、`test/scenarios/orient.txt`、`test/scenarios/levels.txt`（新）、`makefile`、文件（`SCHOOL_TEST.md` 新增 3-0 方向檢查、`WIRING.md`、`SPEC.md`、`test/README.md`）
- **編譯結果**：成功、0 警告；**ROM 4038 / 4096**（剩 58）；**Stack starts at 0x53**
- **模擬器測試**（組語版和 C 參考版都跑，結果相同）：
  | 情境 | 結果 |
  |---|---|
  | `full_run` | `END C=5 T=0428`（和修正前相同） |
  | `events`、`timeup` | 通過 |
  | `orient` | 5 關畫面和地圖一致；4 個方向的傾斜都正確；OLED 3 個畫面（標題、遊戲中、暫停）方向正確 |
  - 堆疊最深 0x6B，錯誤 0
- **實機測試**：未測。只編譯過＋模擬器測過
- **遇到的問題**：課堂 matrix 範例的圖案（H、I）上下對稱，**看不出 byte 的哪一個 bit 在最上面**，`MATRIX_BIT0_IS_TOP = 1` 是推測。另外假設點矩陣模組和 OLED 擺同一個方向
- **需要使用者或聊天端 Claude 決定的事**：實機先做 `SCHOOL_TEST.md` 3-0 的 5 項方向檢查；不對時照表改 `board.h` 一行就好。M1 測試版（`m1-hwtest`）是修正前的版本，方向會不對，屬於預期
- **下一步**：等實機方向檢查結果
- **commit**：f34c212（程式修正）、本筆之後的「模擬器照課堂接法模擬硬體方向」（測試與文件）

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

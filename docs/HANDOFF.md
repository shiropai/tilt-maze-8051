# HANDOFF：聊天端 Claude → Claude Code

> 這裡是聊天端 Claude（claude.ai「微處理機」Project）留給 Claude Code 的待辦與建議。
> **Claude Code**：每次開工先讀這份，完成的項目打勾 `[x]` 並在後面註明 commit（例如 `→ a1b2c3d`）。
> 不要刪除項目；不做的項目改成 `[-]` 並寫原因。
> **聊天端 Claude**：新的指示加在最上面，標日期。

---

## 2026-11-20 23:40　第二批：flash 縮減檢查結果 + 下一步

**檢查結果：通過。** 聊天端 Claude 從 GitHub（5b4ba7a）clone 下來，用 SDCC 4.2.0 獨立編譯：3595 bytes、0 警告、
沒有連結 `_divuint` / `_moduint` / `_mulint` / `_gptrget` / `_gptrput`，Stack starts at 0x51。和你用 4.6.0 量到的 3585 一致。
逐項看過 diff，改動都沒有改變原本的行為（初始化指令與順序、七段與 OLED 的位數邏輯都正確）。flash 預算表很清楚，之後照它走。

### 小修正（順手做，不用單獨 commit）
- [x] `inc/oled_i2c.h`：`OLED_DisplayChar` 的註解還寫「小寫會轉大寫」，已經不是這樣了，改成「不在 FONT_CHARS 裡的字顯示空白」→ 3e42ee3
- [x] `src/oled_i2c.c`：`index` 用 8 位元算 `× 5`，所以字型**最多 51 個字**（51 × 5 = 255）。在 `font.h` 註解寫上這個上限，免得之後加字時默默溢位 → 3e42ee3
- [x] 打一個 git tag `m1-hwtest` 標在目前的 M1 測試版，push tag。之後 M2 改動 `main.c` 後，使用者在學校仍可以 `git checkout m1-hwtest` 燒錄測試版 → 雲端的 Claude Code 只能 push 開發分支，push tag 被擋（HTTP 403）。請使用者在 Mac 上執行 `git tag m1-hwtest 5b4ba7a && git push origin m1-hwtest`（SCHOOL_TEST 第 2 步已寫怎麼切換）

### 下一步
- [ ] **M1 實機測試還沒做，這是目前最大的風險**（OLED、MPU6050 改成查表後都只編譯過）。提醒使用者去學校時優先跑 `SCHOOL_TEST.md`（已提醒；SCHOOL_TEST 第 2 步開頭也寫了「建議先跑 M1」）
- [x] 在 M1 實測之前，可以先開始 M2 的**純邏輯部分**：迷宮資料格式（`levels.c`）、牆壁碰撞（兩軸分開處理，球沿牆滑動）、球閃爍與終點閃爍的畫面。腳位、軸向這些等實測結果再調 → 使用者要求 M2～M7 一次做完，見 DEVLOG 2026-11-30 09:50（87f06ee、3e42ee3）
- [x] M2 開始前先在 DEVLOG 寫下 M2 的 flash 預估，做完再寫實際用量，和預算表對照 → 預估（C 版）超出預算：遊戲 3.2 KB > 可用 2066 bytes，改用組合語言後實際 2179 + 關卡 110 bytes，總計 4043 / 4096（DEVLOG 2026-11-30 09:50）
- [x] 回覆你在 DEVLOG（22:15）提的問題：Mac 已經裝了 SDCC，所以維持 CLAUDE.md 的規則，**收工前一定要 `make` 成功**；學校只負責燒錄與實測。學校電腦的 SDCC 版本可能不同，大小會差幾 bytes，`--code-size 4096` 會擋住超過的情況 → 照做（雲端用 SDCC 4.2.0 編譯，0 警告）。注意現在只剩 53 bytes，學校的 SDCC 如果大幾十 bytes 可能會超過，超過時請回報

### 給使用者的建議（請轉告）
- 遊戲本體只剩約 2 KB，夠做核心玩法，但加分功能（M7）可能放不下。**如果助教或教授能提供 AT89S52（腳位相容、8 KB），換上去最省事**，換了之後改 `makefile` 的 `--code-size 8192 --iram-size 256` 即可
  → 已轉告（2026-11-30）。結果：自訂迷宮確實放不下

---

## 2026-11-20　第一批：專案啟動（M0 → M1）

### 先做（M0）
- [x] 確認 `make` 在使用者的電腦上能編譯（macOS 需要 `brew install sdcc`）→ 原本決定只在學校編譯；後來為了縮減 flash 在 Mac 裝了 SDCC 4.6.0，`make` 成功、0 警告（見 DEVLOG 2026-11-20 23:30）
- [x] `git init`、做第一次 commit（訊息：`[M0] 專案骨架`）→ 8f0ce03
- [x] 建立 GitHub repo 並 push 第一版（先問使用者 repo 名稱與 public / private）→ 8f0ce03，public：https://github.com/shiropai/tilt-maze-8051
- [ ] 問使用者 `PROJECT_CONTEXT.md` 第 5 節的「待確認事項」，答案更新到 `inc/board.h` 和 `PROJECT_CONTEXT.md`（已問。晶片 AT89S51、晶振 11.0592 MHz、七段 8 位已確認並更新 → 本次文件 commit；蜂鳴器、點矩陣 CS、按鍵、燒錄方式仍待確認）
  - 最重要的是**晶片型號**：目前程式 4.6 KB，如果是 4 KB flash 的 AT89S51 就要大幅縮減
    → 確認是 AT89S51；已縮減到 3585 bytes（d30483f、e53daf6、114c63d、326499c、0d9c72b、7d8dea4）
- [ ] 問使用者燒錄器怎麼用，若可以用指令燒錄就加 `make flash`

### 再做（M1 實機驗證）
- [ ] 請使用者燒錄目前的 M1 測試版，照下面清單逐項測試，結果記進 DEVLOG：（清單已整理成 `docs/SCHOOL_TEST.md` 第 2 步；注意 `buzzer_beep` 第一個參數是音高不是聲數，第 1 項應為「響一聲」）
  1. 開機 OLED 顯示 `TILT MAZE` / `M1 HW TEST`，蜂鳴器響一聲
  2. 電腦開序列埠（9600 baud）收到 `TILT MAZE M1 READY`
  3. 傾斜板子，點矩陣上的點會滾動；碰到邊界有短促聲音
  4. 向右傾時點往右、向前傾時點往下？（不對就改 `TILT_X_SIGN` / `TILT_Y_SIGN`）
  5. 兩片點矩陣左右順序對嗎？（不對就改 `MATRIX_NEAR_IS_LEFT`）
  6. OLED 的 AX、AY 隨傾斜改變；POT 隨旋鈕改變；IR 隨手靠近改變
  7. 七段顯示器：右 4 位每秒加 1，左 4 位是旋鈕讀值
  8. 按 INT0（P3_2）暫停，LED 從呼吸燈變全亮；再按一次繼續
  9. 按 INT1（P3_3）點回到中央；電腦送 `r` 也會回中央
- [ ] 依測試結果修正，直到 M1 全部通過

### 給 Claude Code 的提醒
- 目前 `src/main.c` 只是硬體測試，正式遊戲（M2 之後）建議把遊戲邏輯拆到 `src/game.c`、迷宮資料放 `src/levels.c` → 做成 `src/game.asm`（組合語言，因為 C 版放不下）+ `src/levels.c`（3e42ee3、87f06ee）
- 速度優化的方向（M2 之後如果覺得卡再做）：
  - `mpu6050.c` 改成 burst read（一次 I2C 交易讀連續暫存器）
  - `i2c.c` 的 `Delay()` 可以試著縮短，但要實機確認 OLED 和 MPU6050 都還正常
- 如果使用者的晶片其實是 8052（256 bytes RAM），大陣列可以加 `__idata` 放到上半部 RAM，堆疊會比較寬鬆

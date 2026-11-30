;******************************************************************************
;  game.asm — 體感平衡迷宮 Tilt Maze：遊戲主程式（M2～M7），8051 組合語言
;
;  ⚠ 已用 SDCC（sdas8051）組譯通過，並在 test/sim 的模擬器上跑過完整流程，但還沒在實機上跑過。
;
;  為什麼用組合語言：AT89S51 只有 4 KB flash。驅動程式（C，課堂版）約 1.6 KB，
;  同樣的遊戲用 C 寫要 3.2 KB（加驅動約 5.1 KB），放不下；改寫成組合語言後約 2.2 KB（含字串、音效表）。
;  邏輯和 test/ref/main_ref.c（C 參考版，模擬器驗證過）一行一行對應，看不懂時可以對照 C 版。
;
;  和 C 驅動程式的介面（SDCC 呼叫慣例）：
;    - 第 1 個參數放 DPL（16 位元放 DPL/DPH），第 2、3 個參數放 _函式名_PARM_2、_PARM_3
;    - 回傳值在 DPL（16 位元在 DPL/DPH）
;    - C 函式會弄亂 A、B、R0～R7、DPTR，所以呼叫 C 之後要用的值都放在 RAM 變數裡
;
;  狀態機（和 C 參考版相同）：
;    TITLE ─INT0／揮手／UART 's'─▶ CAL（放平 1 秒）─▶ READY（陷阱洞快閃 2 秒）─▶ PLAY
;    PLAY ─INT0─▶ PAUSE ─INT0─▶ PLAY　　　PLAY ─INT1─▶ READY（重來本關，不扣命）
;    PLAY ─到終點─▶ CLEAR ─▶ 下一關 READY；第 5 關之後 ─▶ RESULT（全破）
;    PLAY ─掉洞／時間到─▶ FAIL（扣命）─▶ 同一關 READY；命用完 ─▶ RESULT（Game Over）
;    RESULT ─INT0／INT1─▶ TITLE
;
;  省 RAM：牆壁地圖直接放在 _matrix_fb，球、終點、陷阱洞只在送出畫面前暫時畫上去。
;  省 flash：OLED／UART 文字用「字串樣板」（見 out_str），音效用音符表（見 snd_tick）。
;******************************************************************************

        .module game

        ; ---- 用到的 C 函式與變數（驅動程式） ----
        .globl  _OLED_SetCursor, _OLED_SetCursor_PARM_2, _OLED_DisplayChar, _OLED_Clear
        .globl  _uart_putc, _uart_getc, _sys_ms
        .globl  _buzzer_beep, _buzzer_beep_PARM_2, _led_set, _led_set_PARM_2
        .globl  _seg_write_digit, _seg_write_digit_PARM_2, _seg_clear
        .globl  _matrix_flush, _matrix_clear_fb, _matrix_fb
        .globl  _adc3202_read, _Single_ReadI2C, _Single_ReadI2C_PARM_2, _delay_ms
        .globl  _evt_pause, _evt_select
        .globl  _levels, _tilt_neg, _ir_wave_delta

        ; ---- 給 main.c 和模擬器用的符號 ----
        .globl  _game
        .globl  _state, _level, _lives, _cell, _frac, _vel

ar4     = 0x04                  ; 暫存器組 0 的 R4、R7（給 push / orl direct 用）
ar7     = 0x07

; ---- 狀態 ----
ST_TITLE  = 0
ST_CAL    = 1
ST_READY  = 2
ST_PLAY   = 3
ST_PAUSE  = 4
ST_CLEAR  = 5
ST_FAIL   = 6
ST_RESULT = 7

T_CAL     = 50                  ; 各狀態停留的 frame 數（× 20 ms）
T_READY   = 100
T_CLEAR   = 75
T_FAIL    = 60

FRAME_MS  = 20                  ; 每 20 ms 一個 frame（50 Hz）
LV_COUNT  = 5
LV_SIZE   = 22                  ; 每關 22 bytes，格式見 inc/levels.h
V_MAX     = 48                  ; 速度上限：每個 frame 48/256 格
HIT_SPEED = 13                  ; 撞牆速度 >= 13 才發出「滴」
MPU_ADDR  = 0xD0
ACCEL_XH  = 0x3B                ; ACCEL_XOUT_H；ACCEL_YOUT_H = 0x3D

SEG_DASH  = 0x0A                ; 七段 Code-B 字元
SEG_L     = 0x0D
SEG_P     = 0x0E
SEG_BLANK = 0x0F

; ---- 音效在 snd_tbl 裡的位置 ----
SND_START  = 1
SND_READY  = 4
SND_HOLE   = 15
SND_TIMEUP = 26
SND_CLEAR  = 29
SND_ALL    = 36
SND_OVER   = 47
SND_TICK   = 54
SND_HIGH   = 57
SND_LOW    = 60
SND_MID    = 63

;==============================================================================
;  RAM（共 33 bytes + 6 bits）
;==============================================================================
        .area   DSEG    (DATA)
_cell:      .ds 2               ; 球所在的格子：[0] = x（0..15）、[1] = y（0..7）
_frac:      .ds 2               ; 格子內的位置（0..255，128 = 正中間）
_vel:       .ds 2               ; 速度（有號數，1/256 格 / frame）
off:        .ds 2               ; MPU6050 校正零點
_state:     .ds 1               ; 目前狀態
st_t:       .ds 1               ; 進入狀態後經過的 frame 數（也拿來做閃爍、呼吸燈）
tick5:      .ds 1               ; 每 5 個 frame = 0.1 秒
_level:     .ds 1               ; 目前關卡（0..4）
start_lv:   .ds 1               ; 起始關卡（標題畫面用 INT1 選）
_lives:     .ds 1               ; 剩下的命
mode:       .ds 1               ; 0 = EASY、1 = NORMAL、2 = HARD
goal:       .ds 1               ; 終點格子 (x << 4) | y
holes:      .ds 3               ; 陷阱洞 ×3（一定要緊接在 goal 後面，load_level 一次複製 4 bytes）
tleft:      .ds 2               ; 本關剩下的時間（0.1 秒）
num:        .ds 2               ; 本關已用時間（0.1 秒）；RESULT 時放總時間，給文字樣板顯示
ttotal:     .ds 2               ; 所有過關時間的總和（0.1 秒）
nw:         .ds 2               ; out_num 的工作暫存
ir_base:    .ds 1               ; 標題畫面剛出現時的 IR 讀值（高 8 位）
snd_i:      .ds 1               ; 音效播放位置（0 = 沒有在播）
snd_w:      .ds 1               ; 這個音還要等幾個 frame
last:       .ds 1               ; 上一個 frame 的時間（sys_ms 的低 8 位）
ax_i:       .ds 1               ; axis_step / calibrate 正在處理哪一軸
t0:         .ds 1               ; 迴圈計數（呼叫 C 函式時暫存器會被弄亂，所以放 RAM）
strp:       .ds 2               ; out_str 的字串指標

        .area   BSEG    (BIT)
to_uart:    .ds 1               ; out_str 的輸出：0 = OLED、1 = UART
fail_hole:  .ds 1               ; FAIL 的原因：1 = 掉洞、0 = 時間到
hit:        .ds 1               ; 這個 frame 撞到牆
e0:         .ds 1               ; 這個 frame 有按 INT0（或 UART 's' / 'p'）
e1:         .ds 1               ; 這個 frame 有按 INT1（或 UART 'r'）
dot:        .ds 1               ; out_num：要不要印小數點
to_seg:     .ds 1               ; out_num 的輸出改成七段（右 4 位）

        .area   CSEG    (CODE)

;==============================================================================
;  主迴圈：main.c 初始化完硬體後呼叫 game()，不會回來
;==============================================================================
_game:
        mov     a,#SND_START
        lcall   snd_play
        mov     dptr,#u_ready
        lcall   uart
        clr     a                       ; ST_TITLE
        lcall   goto_state

loop:   ; ---- 電腦端指令：s / p 等於按 INT0，r 等於按 INT1（uart_getc 沒有新字元時回傳 0） ----
        lcall   _uart_getc
        mov     a,dpl
        jz      rx_done
        cjne    a,#0x73,1$              ; 's'
        setb    _evt_pause
1$:     cjne    a,#0x70,2$              ; 'p'
        setb    _evt_pause
2$:     cjne    a,#0x72,loop            ; 'r'
        setb    _evt_select
        sjmp    loop
rx_done:
        ; ---- 每 20 ms 一個 frame（只比低 8 位，差值一樣正確；OLED 卡住的時間不追趕） ----
        lcall   _sys_ms
        mov     a,dpl
        clr     c
        subb    a,last
        cjne    a,#FRAME_MS,3$
3$:     jc      loop
        mov     last,dpl
        inc     st_t
        lcall   snd_tick

        ; ---- 按鍵事件：每個 frame 取出並清掉（在不需要的狀態按了也不會留到下一個狀態） ----
        clr     e0
        jnb     _evt_pause,4$
        clr     _evt_pause
        setb    e0
4$:     clr     e1
        jnb     _evt_select,5$
        clr     _evt_select
        setb    e1
5$:
        mov     a,_state
        mov     dptr,#st_tbl
        lcall   jump3                   ; 依狀態呼叫 st_xxx
        lcall   render
        sjmp    loop

; 跳到表格的第 A 項（每項是一個 3 bytes 的 ljmp）
jump3:  mov     b,#3
        mul     ab
        jmp     @a+dptr

st_tbl: ljmp    st_title
        ljmp    st_cal
        ljmp    st_ready
        ljmp    st_play
        ljmp    st_pause
        ljmp    st_clear
        ljmp    st_fail
        ljmp    st_result

;==============================================================================
;  各狀態每個 frame 要做的事
;==============================================================================
st_title:
        lcall   breathe                 ; 呼吸燈
        mov     _led_set_PARM_2,a
        mov     dpl,#0xFF
        lcall   _led_set

        mov     a,st_t                  ; 每 8 個 frame 讀一次旋鈕 → 三段模式
        anl     a,#7
        jnz     2$
        mov     dpl,#0                  ; ADC_CH_POT
        lcall   _adc3202_read
        mov     a,dph                   ; 12 位元讀值的高 4 位：0..15
        mov     r7,#0
        cjne    a,#5,10$
10$:    jc      11$                     ; 0..4 → EASY
        inc     r7
        cjne    a,#11,12$
12$:    jc      11$                     ; 5..10 → NORMAL
        inc     r7                      ; 11..15 → HARD
11$:    mov     a,r7
        cjne    a,mode,13$
        sjmp    2$
13$:    mov     mode,a
        mov     dptr,#s_mode
        lcall   oled

2$:     jnb     e1,3$                   ; INT1：換起始關卡
        inc     start_lv
        mov     a,start_lv
        cjne    a,#LV_COUNT,14$
        mov     start_lv,#0
14$:    mov     _level,start_lv
        lcall   load_level
        mov     dptr,#s_lvl
        lcall   oled
        mov     a,#SND_HIGH
        lcall   snd_play

3$:     mov     dpl,#1                  ; 揮手：IR 讀值和基準差太多
        lcall   _adc3202_read
        lcall   adc_hi8
        clr     c
        subb    a,ir_base
        jnc     15$
        cpl     a                       ; 取絕對值
        inc     a
15$:    mov     r7,a
        jb      e0,go_cal               ; INT0 直接開始
        mov     a,st_t                  ; 進入標題 0.5 秒後才偵測揮手
        add     a,#(256 - 26)
        jnc     stt_ret
        mov     dptr,#_ir_wave_delta
        clr     a
        movc    a,@a+dptr
        clr     c
        subb    a,r7                    ; 門檻 - 差值 < 0 → 揮手
        jnc     stt_ret
go_cal: mov     a,#ST_CAL
        ljmp    goto_state
stt_ret:
        ret

st_cal:
        mov     a,st_t
        cjne    a,#T_CAL,1$
        lcall   calibrate               ; 開始一場新遊戲
        mov     _lives,#3
        clr     a
        mov     ttotal,a
        mov     ttotal+1,a
        mov     _level,start_lv
        mov     dptr,#s_game
        lcall   oled
        mov     dptr,#u_start
        lcall   uart
        mov     a,#ST_READY
        ljmp    goto_state
1$:     ret

st_ready:
        mov     a,st_t
        cjne    a,#T_READY,1$
        mov     _state,#ST_PLAY
        mov     tick5,#0
1$:     ret

st_play:
        clr     hit
        clr     a
        lcall   axis_step               ; 先 x
        mov     a,#1
        lcall   axis_step               ; 再 y
        jnb     hit,1$
        mov     a,snd_i                 ; 沒有在播其他音效時才「滴」
        jnz     1$
        mov     a,#SND_TICK
        lcall   snd_play

1$:     ; ---- M7 熱感應：LED 亮度 = 16 − (|dx| + |dy|)，越靠近終點越亮，最暗 2 ----
        lcall   ball_cell
        mov     r6,a
        swap    a
        anl     a,#0x0F
        mov     r5,a                    ; 球 x
        mov     a,goal
        swap    a
        anl     a,#0x0F
        clr     c
        subb    a,r5
        jnc     2$
        cpl     a
        inc     a
2$:     mov     r5,a                    ; |dx|
        mov     a,r6
        anl     a,#7
        mov     r4,a                    ; 球 y
        mov     a,goal
        anl     a,#7
        clr     c
        subb    a,r4
        jnc     3$
        cpl     a
        inc     a
3$:     add     a,r5                    ; |dx| + |dy|
        mov     r5,a
        mov     a,#16
        clr     c
        subb    a,r5
        jc      4$
        cjne    a,#2,5$
5$:     jnc     6$
4$:     mov     a,#2
6$:     lcall   led_lives

        ; ---- 到終點？掉洞？ ----
        lcall   ball_cell
        cjne    a,goal,7$
        mov     a,#ST_CLEAR
        ljmp    goto_state
7$:     cjne    a,holes,8$
        sjmp    in_hole
8$:     cjne    a,holes+1,9$
        sjmp    in_hole
9$:     cjne    a,holes+2,pl_timer
in_hole:
        setb    fail_hole
        mov     a,#ST_FAIL
        ljmp    goto_state

pl_timer:
        ; ---- 每 0.1 秒：倒數、累計已用時間 ----
        inc     tick5
        mov     a,tick5
        cjne    a,#5,11$
        mov     tick5,#0
        inc     num
        mov     a,num
        jnz     12$
        inc     num+1
12$:    mov     a,tleft
        jnz     13$
        dec     tleft+1
13$:    dec     tleft
        mov     a,tleft
        orl     a,tleft+1
        jnz     14$
        clr     fail_hole               ; 時間到
        mov     a,#ST_FAIL
        ljmp    goto_state
14$:    lcall   seg_tleft

11$:    jnb     e0,15$                  ; INT0：暫停
        mov     a,#ST_PAUSE
        ljmp    goto_state
15$:    jnb     e1,16$                  ; INT1：重來本關（不扣命）
        mov     a,#SND_HIGH
        lcall   snd_play
        mov     a,#ST_READY
        ljmp    goto_state
16$:    ret

st_pause:
        lcall   breathe
        lcall   led_lives
        jnb     e0,1$
        mov     _state,#ST_PLAY         ; 繼續（不重新進入 PLAY，時間接著算）
        mov     dpl,#4
        mov     _seg_write_digit_PARM_2,#SEG_BLANK
        lcall   _seg_write_digit
        mov     dptr,#s_unpause
        lcall   oled
        mov     a,#SND_MID
        lcall   snd_play
        mov     dptr,#u_resume
        ljmp    uart
1$:     ret

st_clear:
        mov     a,st_t                  ; 整片反相閃 4 次（第 8、16、24、32 個 frame）
        anl     a,#7
        jnz     1$
        mov     a,st_t
        add     a,#(256 - 40)
        jc      1$
        mov     r0,#_matrix_fb
        mov     r7,#16
2$:     mov     a,@r0
        cpl     a
        mov     @r0,a
        inc     r0
        djnz    r7,2$
1$:     mov     a,st_t
        cjne    a,#T_CLEAR,3$
        inc     _level
        mov     a,_level
        cjne    a,#LV_COUNT,4$
        mov     a,#ST_RESULT
        ljmp    goto_state
4$:     mov     a,#ST_READY
        ljmp    goto_state
3$:     ret

st_fail:
        mov     a,st_t
        cjne    a,#T_FAIL,1$
        mov     a,_lives
        jz      2$
        mov     a,#ST_READY
        ljmp    goto_state
2$:     mov     a,#ST_RESULT
        ljmp    goto_state
1$:     ret

st_result:
        mov     a,_lives                ; 全破：LED 全亮；Game Over：閃爍
        jnz     1$
        mov     a,st_t
        anl     a,#16
        jz      2$
1$:     mov     a,#16
2$:     mov     _led_set_PARM_2,a
        mov     dpl,#0xFF
        lcall   _led_set
        jb      e0,3$
        jnb     e1,4$
3$:     clr     a                       ; 回標題
        ljmp    goto_state
4$:     ret

;==============================================================================
;  狀態切換：A = 新狀態。做「進入這個狀態時」的事（畫面、聲音、UART）
;==============================================================================
goto_state:
        mov     _state,a
        mov     st_t,#0
        mov     dptr,#gs_tbl
        ljmp    jump3

gs_tbl: ljmp    gs_title
        ljmp    gs_cal
        ljmp    gs_ready
        ljmp    gs_none                 ; PLAY：由 READY / PAUSE 直接改 _state，不經過這裡
        ljmp    gs_pause
        ljmp    gs_clear
        ljmp    gs_fail
        ljmp    gs_result

gs_title:
        mov     _level,start_lv
        lcall   load_level
        mov     dptr,#s_title
        lcall   oled
        mov     t0,#8                   ; 七段全部顯示「-」
1$:     mov     a,t0
        dec     a
        mov     dpl,a
        mov     _seg_write_digit_PARM_2,#SEG_DASH
        lcall   _seg_write_digit
        djnz    t0,1$
        mov     dpl,#1                  ; ADC_CH_IR：記下「沒有手」的讀值
        lcall   _adc3202_read
        lcall   adc_hi8
        mov     ir_base,a
gs_none:
        ret

gs_cal:
        mov     dptr,#s_cal
        lcall   oled
        mov     _led_set_PARM_2,#16
        mov     dpl,#0xFF
        lcall   _led_set
        mov     a,#SND_START
        ljmp    snd_play

gs_ready:
        lcall   load_level
        clr     a
        mov     num,a
        mov     num+1,a
        mov     dptr,#s_ready
        lcall   oled
        lcall   _seg_clear
        mov     dpl,#7                  ; 七段：「L1   60.0」
        mov     _seg_write_digit_PARM_2,#SEG_L
        lcall   _seg_write_digit
        mov     a,_level
        inc     a
        mov     _seg_write_digit_PARM_2,a
        mov     dpl,#6
        lcall   _seg_write_digit
        lcall   seg_tleft
        mov     a,#16
        lcall   led_lives
        mov     a,#SND_READY
        lcall   snd_play
        mov     dptr,#u_level
        ljmp    uart

gs_pause:
        mov     dpl,#4                  ; 七段第 5 位顯示「P」
        mov     _seg_write_digit_PARM_2,#SEG_P
        lcall   _seg_write_digit
        mov     dptr,#s_paused
        lcall   oled
        mov     a,#SND_LOW
        lcall   snd_play
        mov     dptr,#u_pause
        ljmp    uart

gs_clear:
        mov     a,ttotal                ; ttotal += num（本關用的時間）
        add     a,num
        mov     ttotal,a
        mov     a,ttotal+1
        addc    a,num+1
        mov     ttotal+1,a
        mov     dptr,#u_clear
        lcall   uart
        mov     dptr,#s_clear
        lcall   oled
        mov     _led_set_PARM_2,#16
        mov     dpl,#0xFF
        lcall   _led_set
        mov     a,#SND_CLEAR
        ljmp    snd_play

gs_fail:
        dec     _lives
        mov     a,#16
        lcall   led_lives
        jnb     fail_hole,1$
        mov     dptr,#s_hole
        lcall   oled
        mov     a,#SND_HOLE
        lcall   snd_play
        mov     dptr,#u_hole
        ljmp    uart
1$:     mov     dptr,#s_timeup
        lcall   oled
        mov     a,#SND_TIMEUP
        lcall   snd_play
        mov     dptr,#u_timeup
        ljmp    uart

gs_result:
        mov     dptr,#s_allclear
        mov     a,#SND_ALL
        mov     r7,_lives
        cjne    r7,#0,1$
        mov     dptr,#s_gameover
        mov     a,#SND_OVER
1$:     lcall   snd_play                ; snd_play 不會動到 DPTR
        lcall   oled
        mov     num,ttotal
        mov     num+1,ttotal+1
        mov     dptr,#u_end
        lcall   uart
        mov     dptr,#s_result
        lcall   oled
        lcall   _matrix_clear_fb
        lcall   _seg_clear
        ljmp    seg_num

;==============================================================================
;  物理
;==============================================================================

; 讀 MPU6050 一軸的高位元組：A = 軸（0 = x、1 = y）→ A = 讀值（有號數，±2g 時 1g ≈ 64）
read_axis:
        rl      a
        add     a,#ACCEL_XH
        mov     _Single_ReadI2C_PARM_2,a
        mov     dpl,#MPU_ADDR
        lcall   _Single_ReadI2C
        mov     a,dpl
        ret

; 校正：兩軸各讀 16 次取平均當零點（只在開始遊戲時做一次，約 0.2 秒）
calibrate:
        mov     ax_i,#0
1$:     clr     a
        mov     nw,a
        mov     nw+1,a
        mov     t0,#16
2$:     mov     a,ax_i
        lcall   read_axis
        mov     r7,#0                   ; 有號數擴充成 16 位元再加
        jnb     acc.7,3$
        mov     r7,#0xFF
3$:     add     a,nw
        mov     nw,a
        mov     a,r7
        addc    a,nw+1
        mov     nw+1,a
        mov     dpl,#5
        mov     dph,#0
        lcall   _delay_ms
        djnz    t0,2$
        mov     a,nw                    ; 總和 / 16 的低 8 位 = (高位 << 4) | (低位 >> 4)
        swap    a
        anl     a,#0x0F
        mov     r7,a
        mov     a,nw+1
        swap    a
        anl     a,#0xF0
        orl     a,r7
        mov     r7,a
        mov     a,ax_i
        add     a,#off
        mov     r0,a
        mov     @r0,ar7
        inc     ax_i
        mov     a,ax_i
        cjne    a,#2,1$
        ret

; 一個軸的物理（A = 軸）：傾斜 → 速度（含摩擦）→ 位置。
; 要跨進新的格子時，如果那格出界或是牆，就留在原格、速度反向減半（兩軸分開算，球才會沿著牆滑）。
axis_step:
        mov     ax_i,a
        lcall   read_axis
        mov     r6,a
        mov     a,ax_i
        add     a,#off
        mov     r0,a
        mov     a,r6
        clr     c
        subb    a,@r0                   ; t = 讀值 - 零點
        mov     r6,a
        mov     a,ax_i                  ; 方向修正（board.h 的 TILT_X_SIGN / TILT_Y_SIGN）
        mov     dptr,#_tilt_neg
        movc    a,@a+dptr
        jz      1$
        clr     a
        clr     c
        subb    a,r6
        mov     r6,a
1$:     mov     a,r6                    ; t >>= 3（有號數右移）
        mov     c,acc.7
        rrc     a
        mov     c,acc.7
        rrc     a
        mov     c,acc.7
        rrc     a
        mov     r6,a
        mov     a,ax_i
        add     a,#_vel
        mov     r1,a
        mov     a,@r1                   ; v
        mov     r7,mode                 ; v += t ×（mode + 1）：EASY 1/8、NORMAL 1/4、HARD 3/8
        inc     r7
2$:     add     a,r6
        djnz    r7,2$
        mov     r5,a                    ; 摩擦：v -= v >> 4
        swap    a
        anl     a,#0x0F
        jnb     acc.3,3$
        orl     a,#0xF0
3$:     xch     a,r5
        clr     c
        subb    a,r5
        jb      acc.7,4$                ; 速度限制 ±V_MAX
        cjne    a,#(V_MAX + 1),5$
5$:     jc      6$
        mov     a,#V_MAX
        sjmp    6$
4$:     cjne    a,#(256 - V_MAX),7$
7$:     jnc     6$
        mov     a,#(256 - V_MAX)
6$:     mov     r5,a                    ; r5 = 新速度

        mov     a,ax_i
        add     a,#_frac
        mov     r0,a
        mov     a,r5
        add     a,@r0                   ; 新的格內位置（進位 / 借位 = 跨到隔壁格）
        mov     r4,a
        mov     a,r5
        jb      acc.7,8$
        clr     a
        addc    a,#0                    ; 往正方向：進位 → +1
        sjmp    9$
8$:     clr     a
        addc    a,#0xFF                 ; 往負方向：沒進位 → -1
9$:     jz      no_cross
        mov     r3,a
        mov     a,ax_i
        add     a,#_cell
        mov     r1,a
        mov     a,@r1
        add     a,r3
        mov     r3,a                    ; r3 = 新的格子座標（-1 會變成 0xFF，也算出界）
        mov     a,ax_i
        jnz     10$
        mov     a,r3                    ; x 軸：0..15
        cjne    a,#16,11$
11$:    jnc     blocked
        swap    a
        orl     a,_cell+1
        sjmp    12$
10$:    mov     a,r3                    ; y 軸：0..7
        cjne    a,#8,13$
13$:    jnc     blocked
        mov     r2,a
        mov     a,_cell
        swap    a
        orl     a,r2
12$:    lcall   px_sel                  ; 那一格是牆嗎？（px_sel 只動 R0、R7、DPTR）
        anl     a,@r0
        jnz     blocked
        mov     a,r3
        mov     @r1,a                   ; 走進新的格子
no_cross:
        mov     a,ax_i
        add     a,#_frac
        mov     r0,a
        mov     a,r4
        mov     @r0,a
        sjmp    save_v
blocked:
        mov     a,r5                    ; |v| >= HIT_SPEED 才算「撞牆」
        jnb     acc.7,14$
        cpl     a
        inc     a
14$:    add     a,#(256 - HIT_SPEED)
        jnc     15$
        setb    hit
15$:    mov     a,r5                    ; v = -(v >> 1)
        mov     c,acc.7
        rrc     a
        cpl     a
        inc     a
        mov     r5,a
save_v: mov     a,ax_i
        add     a,#_vel
        mov     r0,a
        mov     a,r5
        mov     @r0,a
        ret

;==============================================================================
;  關卡、點矩陣
;==============================================================================

; 載入 _level 那一關：牆壁 → _matrix_fb，球放在起點正中間，終點、陷阱洞、時間限制
load_level:
        mov     a,_level
        mov     b,#LV_SIZE
        mul     ab
        mov     dptr,#_levels
        add     a,dpl
        mov     dpl,a
        clr     a
        addc    a,dph
        mov     dph,a
        mov     r0,#_matrix_fb
        mov     r7,#16
1$:     clr     a
        movc    a,@a+dptr
        mov     @r0,a
        inc     dptr
        inc     r0
        djnz    r7,1$
        clr     a                       ; 起點
        movc    a,@a+dptr
        inc     dptr
        mov     r6,a
        swap    a
        anl     a,#0x0F
        mov     _cell,a
        mov     a,r6
        anl     a,#7
        mov     _cell+1,a
        mov     _frac,#128
        mov     _frac+1,#128
        clr     a
        mov     _vel,a
        mov     _vel+1,a
        mov     r0,#goal                ; 終點 + 陷阱洞 ×3
        mov     r7,#4
2$:     clr     a
        movc    a,@a+dptr
        mov     @r0,a
        inc     dptr
        inc     r0
        djnz    r7,2$
        clr     a                       ; 時間限制（秒）× 10
        movc    a,@a+dptr
        mov     b,#10
        mul     ab
        mov     tleft,a
        mov     tleft+1,b
        ret

; A = 格子 (x << 4) | y → R0 = _matrix_fb 裡那個 byte 的位址、A = 位元遮罩（只動 R0、R7、DPTR）
px_sel:
        mov     r7,a
        anl     a,#0x07
        xch     a,r7                    ; r7 = y
        jnb     acc.7,1$                ; x >= 8 → 右片（索引 + 8）
        orl     ar7,#8
1$:     swap    a
        anl     a,#7
        mov     dptr,#bit_tbl
        movc    a,@a+dptr
        xch     a,r7
        add     a,#_matrix_fb
        mov     r0,a
        mov     a,r7
        ret

px_on:  lcall   px_sel
        orl     a,@r0
        mov     @r0,a
        ret

px_off: lcall   px_sel
        cpl     a
        anl     a,@r0
        mov     @r0,a
        ret

ball_cell:                              ; A = 球的格子 (x << 4) | y
        mov     a,_cell
        swap    a
        orl     a,_cell+1
        ret

; 送出畫面：球亮 6 暗 2 個 frame（快閃）；終點亮暗各 16 個 frame（慢閃）；READY 時陷阱洞快閃
render:
        mov     a,_state
        cjne    a,#ST_CLEAR,1$
        sjmp    flush
1$:     cjne    a,#ST_RESULT,rd_ov
flush:  ljmp    _matrix_flush
rd_ov:  cjne    a,#ST_READY,3$
        mov     a,st_t
        jnb     acc.2,3$
        mov     a,holes
        lcall   px_on
        mov     a,holes+1
        lcall   px_on
        mov     a,holes+2
        lcall   px_on
3$:     mov     a,st_t
        jnb     acc.4,4$
        mov     a,goal
        lcall   px_on
4$:     mov     a,st_t
        anl     a,#7
        add     a,#(256 - 6)
        jc      5$
        lcall   ball_cell
        lcall   px_on
5$:     lcall   _matrix_flush
        mov     a,holes                 ; 送完馬上擦掉（它們永遠不會在牆上）
        lcall   px_off
        mov     a,holes+1
        lcall   px_off
        mov     a,holes+2
        lcall   px_off
        mov     a,goal
        lcall   px_off
        lcall   ball_cell
        ljmp    px_off

;==============================================================================
;  LED、七段
;==============================================================================

breathe:                                ; A = 呼吸燈亮度 0..15..0（週期 32 個 frame）
        mov     a,st_t
        anl     a,#31
        jnb     acc.4,1$
        cpl     a
        anl     a,#15
1$:     ret

led_lives:                              ; A = 亮度；剩幾命就亮幾顆 LED
        mov     _led_set_PARM_2,a
        mov     a,_lives
        mov     dptr,#lives_tbl
        movc    a,@a+dptr
        mov     dpl,a
        ljmp    _led_set

seg_tleft:                              ; 七段右 4 位顯示剩下的時間「45.6」
        mov     nw,tleft
        mov     (nw + 1),(tleft + 1)
        sjmp    seg_nw
seg_num:                                ; 七段右 4 位顯示 num（0.1 秒）
        mov     nw,num
        mov     (nw + 1),(num + 1)
seg_nw: setb    to_seg
        setb    dot
        lcall   out_num
        clr     to_seg
        ret

adc_hi8:                                ; DPH:DPL（12 位元 ADC）>> 4 → A
        mov     a,dpl
        swap    a
        anl     a,#0x0F
        mov     r7,a
        mov     a,dph
        swap    a
        anl     a,#0xF0
        orl     a,r7
        ret

;==============================================================================
;  聲音：snd_tbl 的音符序列，每個 frame 播一步，不卡住主迴圈
;==============================================================================

snd_play:                               ; A = 音效在 snd_tbl 的位置（不動 DPTR）
        mov     snd_i,a
        mov     snd_w,#0
        ret

snd_tick:
        mov     a,snd_i
        jz      1$
        mov     a,snd_w
        jz      2$
        dec     snd_w
1$:     ret
2$:     mov     a,snd_i
        mov     dptr,#snd_tbl
        movc    a,@a+dptr               ; 半週期（0 = 結束、255 = 休止）
        jnz     3$
        mov     snd_i,a
        ret
3$:     mov     r7,a
        mov     a,snd_i
        inc     a
        movc    a,@a+dptr               ; 長度（frame）
        mov     snd_w,a
        inc     snd_i
        inc     snd_i
        cjne    r7,#255,4$
        ret
4$:     swap    a                       ; 響 長度 × 16 ms（比 frame 短一點，音和音之間有間隔）
        mov     r6,a
        anl     a,#0xF0
        mov     _buzzer_beep_PARM_2,a
        mov     a,r6
        anl     a,#0x0F
        mov     (_buzzer_beep_PARM_2 + 1),a
        mov     dpl,r7
        ljmp    _buzzer_beep

;==============================================================================
;  文字輸出：OLED 與 UART 共用同一套「字串樣板」
;
;  樣板裡的特殊 byte：
;    0x80 | 行   OLED 游標移到第「行」行最左邊
;    0xC0 | 行   OLED 游標移到第「行」行第 36 點（6 個字之後，放數字）
;    1 關卡（1～5）  2 剩下的命  3 模式數字  4 模式名稱  5 過了幾關
;    6 num 的 4 位數（UART）  7 num 顯示成「123.4」（OLED）  8 清除 OLED
;    10 換行（UART 送出 \r\n）
;==============================================================================

oled:   clr     to_uart                 ; DPTR = 樣板
        sjmp    out_str
uart:   setb    to_uart

out_str:
        mov     strp,dpl
        mov     (strp + 1),dph
os_next:
        mov     dpl,strp
        mov     dph,(strp + 1)
        clr     a
        movc    a,@a+dptr
        inc     dptr
        mov     strp,dpl
        mov     (strp + 1),dph
        jnz     1$
        ret
1$:     jnb     acc.7,2$
        mov     r7,a                    ; 游標
        anl     a,#7
        mov     dpl,a
        mov     a,r7
        anl     a,#0x40
        jz      3$
        mov     a,#36
3$:     mov     _OLED_SetCursor_PARM_2,a
        lcall   _OLED_SetCursor
        ljmp    os_next
2$:     cjne    a,#9,4$
4$:     jnc     os_plain                ; 9 以上是一般字元
        dec     a
        rl      a
        mov     dptr,#os_tbl
        jmp     @a+dptr
os_tbl: sjmp    c_level
        sjmp    c_lives
        sjmp    c_mode
        sjmp    c_modenm
        sjmp    c_done
        sjmp    c_num4
        sjmp    c_numt
        sjmp    c_cls

c_level:
        mov     a,_level
        inc     a
        sjmp    c_digit
c_lives:
        mov     a,_lives
        sjmp    c_digit
c_mode: mov     a,mode
        sjmp    c_digit
c_done: mov     a,_level
        clr     c
        subb    a,start_lv
c_digit:
        add     a,#0x30                 ; '0'
os_plain:
        cjne    a,#10,5$
        mov     a,#13                   ; '\n' → 先送 '\r'
        lcall   out_raw
        mov     a,#10
5$:     lcall   out_raw
        ljmp    os_next
c_num4: clr     dot
        sjmp    c_numx
c_numt: setb    dot
c_numx: mov     nw,num
        mov     (nw + 1),(num + 1)
        lcall   out_num
        ljmp    os_next
c_cls:  lcall   _OLED_Clear
        ljmp    os_next
c_modenm:                               ; mode_names 的第 mode × 6 個字開始印 6 個字
        mov     a,mode
        mov     b,#6
        mul     ab
        mov     nw,a
        mov     t0,#6
7$:     mov     a,nw
        mov     dptr,#mode_names
        movc    a,@a+dptr
        lcall   out_raw
        inc     nw
        djnz    t0,7$
        ljmp    os_next

out_raw:                                ; A = 字元 → OLED、UART 或七段
        jb      to_seg,2$
        mov     dpl,a
        jb      to_uart,1$
        ljmp    _OLED_DisplayChar
1$:     ljmp    _uart_putc
2$:     anl     a,#0x8F                 ; 七段（只有 out_num 會用）：'0'～'9' → 0～9，bit7 = 小數點
        mov     _seg_write_digit_PARM_2,a
        mov     a,t0                    ; 第 t0 位數 → 七段第 t0 - 1 位（0 = 最右邊）
        dec     a
        mov     dpl,a
        ljmp    _seg_write_digit

; 把 nw 印成 4 位數（補 0）。dot = 1 時是 0.1 秒：文字在最後一位前面加「.」（「012.3」），
; 七段則在倒數第 2 位點亮小數點。用 10 的次方一直減，不用除法。nw 會被改掉。
; 注意：out_raw 會呼叫 C 函式（弄亂 R0～R7），所以 R4 要先 push 保護。
out_num:
        mov     t0,#4
1$:     mov     a,t0
        dec     a
        rl      a
        mov     r6,a
        mov     dptr,#p10_tbl
        movc    a,@a+dptr
        mov     r5,a                    ; 10^k 低位
        mov     a,r6
        inc     a
        movc    a,@a+dptr
        mov     r6,a                    ; 10^k 高位
        mov     r4,#0x30
2$:     clr     c
        mov     a,nw
        subb    a,r5
        mov     r3,a
        mov     a,(nw + 1)
        subb    a,r6
        jc      3$
        mov     (nw + 1),a
        mov     nw,r3
        inc     r4
        sjmp    2$
3$:     jnb     dot,4$
        mov     a,t0
        jb      to_seg,5$
        cjne    a,#1,4$                 ; 文字：最後一位前面印「.」
        push    ar4
        mov     a,#0x2E
        lcall   out_raw
        pop     ar4
        sjmp    4$
5$:     cjne    a,#2,4$                 ; 七段：倒數第 2 位加小數點
        orl     ar4,#0x80
4$:     mov     a,r4
        lcall   out_raw
        djnz    t0,1$
        ret

;==============================================================================
;  常數表
;==============================================================================
p10_tbl:    .db 1, 0, 10, 0, 100, 0, 0xE8, 0x03         ; 1、10、100、1000（低位在前）
bit_tbl:    .db 0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01
lives_tbl:  .db 0x00, 0x01, 0x03, 0x07                  ; 剩幾命就亮幾顆 LED
mode_names: .ascii "EASY  NORMALHARD  "

; 音效：每個音 = 半週期（250 us 為單位，255 = 休止）, 長度（frame）；0 = 結束
; 半週期 1 = 2 kHz、2 = 1 kHz、3 ≈ 667 Hz、4 = 500 Hz、8 = 250 Hz
snd_tbl:
        .db 0
        .db 2, 8, 0                                     ;  1 開始：中音一聲
        .db 3, 3, 255, 30, 3, 3, 255, 30, 1, 10, 0      ;  4 READY：嗶、嗶、高音
        .db 2, 4, 3, 4, 4, 4, 6, 4, 8, 10, 0            ; 15 掉洞：由高往下滑
        .db 8, 30, 0                                    ; 26 時間到：低音長音
        .db 4, 6, 3, 6, 2, 14, 0                        ; 29 過關：上升三音
        .db 5, 6, 4, 6, 3, 6, 2, 6, 1, 20, 0            ; 36 全破：上升五音
        .db 8, 12, 255, 6, 10, 30, 0                    ; 47 Game Over：兩聲低音
        .db 1, 1, 0                                     ; 54 撞牆：很短的高音
        .db 1, 3, 0                                     ; 57 選關／重來：短高音
        .db 4, 5, 0                                     ; 60 暫停：低音
        .db 2, 5, 0                                     ; 63 繼續：中音

; OLED 樣板（0x80 | 行 = 游標到行首；0xC0 | 行 = 游標到第 36 點）
s_title:    .db 8, 0x80
            .ascii "TILT MAZE"
            .db 0x82
            .ascii "MODE: "
            .db 4, 0x83
            .ascii "LEVEL:"
            .db 1, 0x85
            .ascii "WAVE OR PRESS"
            .db 0
s_mode:     .db 0xC2, 4, 0
s_lvl:      .db 0xC3, 1, 0
s_cal:      .db 8, 0x83
            .ascii "HOLD FLAT"
            .db 0
s_game:     .db 8, 0x80
            .ascii "LEVEL:"
            .db 0x81
            .ascii "LIVES:"
            .db 0x82
            .ascii "MODE: "
            .db 4, 0
s_ready:    .db 0xC0, 1, 0xC1, 2        ; 更新關卡、命，然後接著 s_unpause 清掉第 4、5 行
s_unpause:  .db 0x84
            .ascii "       "                ; 第 4 行最長是「TIME UP」7 個字
            .db 0x85
            .ascii "          "             ; 第 5 行最長是「TIME:012.3」10 個字
            .db 0
s_paused:   .db 0x84
            .ascii "PAUSED"
            .db 0
s_clear:    .db 0x84
            .ascii "CLEAR"
            .db 0x85
            .ascii "TIME:"
            .db 7, 0
s_hole:     .db 0xC1, 2, 0x84
            .ascii "HOLE"
            .db 0
s_timeup:   .db 0xC1, 2, 0x84
            .ascii "TIME UP"
            .db 0
s_allclear: .db 8, 0x80
            .ascii "ALL CLEAR"
            .db 0
s_gameover: .db 8, 0x80
            .ascii "GAME OVER"
            .db 0
s_result:   .db 0x82
            .ascii "LEVELS:"
            .db 5, 0x83
            .ascii "TIME:"
            .db 7, 0x86
            .ascii "PRESS TO RESTART"
            .db 0

; UART 樣板（9600 8N1，每行 \r\n；協定見 docs/SPEC.md）
u_ready:    .ascii "READY"
            .db 10, 0
u_start:    .ascii "START M"
            .db 3, 10, 0
u_level:    .ascii "LEVEL "
            .db 1, 10, 0
u_pause:    .ascii "PAUSE"
            .db 10, 0
u_resume:   .ascii "RESUME"
            .db 10, 0
u_clear:    .ascii "CLEAR "
            .db 1
            .ascii " T="
            .db 6, 10, 0
u_hole:     .ascii "HOLE "
            .db 1
            .ascii " LIFE="
            .db 2, 10, 0
u_timeup:   .ascii "TIMEUP "
            .db 1
            .ascii " LIFE="
            .db 2, 10, 0
u_end:      .ascii "END C="
            .db 5
            .ascii " T="
            .db 6, 10, 0

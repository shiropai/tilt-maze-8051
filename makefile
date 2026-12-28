# 體感平衡迷宮 — SDCC makefile（沿用課堂實驗的結構）
#   make        編譯，產生 ./main.hex
#   make clean  清除 obj/ 和 main.hex
#   make size   顯示記憶體使用量：ROM（上限 4096）與 RAM 堆疊起點（不要超過 0x60）
#
# 晶片是 AT89S51：4 KB flash、128 B 內部 RAM。LD_FLAG 讓連結器照這個大小檢查，
# 超過時 make 會直接失敗，不用等到燒錄才發現。

OBJ_DIR=obj
OBJ_PATH=./obj/
SRC_PATH_FROM_OBJ=./src
INC_PATH_FROM_OBJ=./inc

OUTPUT_FLAG=-o ./obj/
C_FLAG=-I $(INC_PATH_FROM_OBJ) $(CFLAGS_EXTRA)
LD_FLAG=--code-size $(CODE_SIZE) --iram-size $(IRAM_SIZE)
CODE_SIZE?=4096
IRAM_SIZE?=128

CC:=sdcc
ixh2hex:=packihx
hex_file:=main.hex
ihx_file:=main.ihx
main_rel:=main.rel

cur_path:=${wildcard $(SRC_PATH_FROM_OBJ)/*.c}
cur_src:=${notdir $(cur_path)}
asm_path:=${wildcard $(SRC_PATH_FROM_OBJ)/*.asm}
asm_src:=${notdir $(asm_path)}
cur_obj:=${patsubst %.c, %.rel, $(cur_src)} ${patsubst %.asm, %.rel, $(asm_src)}
final_rel:=${filter-out $(main_rel), $(cur_obj)}
inc_path:=${wildcard $(INC_PATH_FROM_OBJ)/*.h}

ifneq ($(OBJ_DIR), $(wildcard $(OBJ_DIR)))
	SHELL_HACK := $(shell mkdir $(OBJ_DIR))
endif

vpath %.rel $(OBJ_DIR)
vpath %.ihx $(OBJ_DIR)
vpath %.c $(SRC_PATH_FROM_OBJ)
vpath %.asm $(SRC_PATH_FROM_OBJ)

all:$(ihx_file)
	$(ixh2hex) $(OBJ_PATH)$(ihx_file) > $(OBJ_PATH)$(hex_file)
	@cp $(OBJ_PATH)$(hex_file) .

$(ihx_file):$(cur_obj)
	cd $(OBJ_PATH) && $(CC) $(LD_FLAG) $(main_rel) $(final_rel)

%.rel: %.c $(inc_path)
	$(CC) -c $(SRC_PATH_FROM_OBJ)/$*.c $(C_FLAG) $(OUTPUT_FLAG)

# 組合語言（遊戲本體 game.asm）：用 SDCC 附的 sdas8051 組譯
%.rel: %.asm
	sdas8051 -plosgff $(OBJ_PATH)$*.rel $(SRC_PATH_FROM_OBJ)/$*.asm

size: all
	@grep -A 30 "Internal RAM layout" $(OBJ_PATH)main.mem | tail -n 12

.PHONY: clean size ref sim
clean:
	@rm -rf $(OBJ_PATH)
	@rm -f $(hex_file) ref.hex
	@echo remove obj and main.hex

# ---- 測試用（見 test/README.md）----
# make ref：把 C 參考版 test/ref/main_ref.c 編成 ref.hex（8 KB flash / 256 B RAM，只能在模擬器上跑，不能燒）
REF_DIR=obj/ref
ref:
	@mkdir -p $(REF_DIR)
	@for f in $(filter-out main.c,$(cur_src)); do \
	    $(CC) -c $(SRC_PATH_FROM_OBJ)/$$f $(C_FLAG) -o ./$(REF_DIR)/ || exit 1; done
	$(CC) -c test/ref/main_ref.c $(C_FLAG) -o ./$(REF_DIR)/
	cd $(REF_DIR) && $(CC) --code-size 8192 --iram-size 256 main_ref.rel $(patsubst %.c,%.rel,$(filter-out main.c,$(cur_src)))
	packihx $(REF_DIR)/main_ref.ihx > ref.hex

# make sim：編譯模擬器，跑四個情境（orient = 硬體方向檢查）（需要 gcc）。任何一個情境有錯誤就失敗
SIM=obj/sim
sim: all
	gcc -O2 -w -o $(SIM) test/sim/sim.c test/sim/emu/core.c test/sim/emu/opcodes.c test/sim/emu/disasm.c
	$(SIM) main.hex obj/main.map test/scenarios/full_run.txt 135 > obj/full_run.log
	$(SIM) main.hex obj/main.map test/scenarios/events.txt 58 > obj/events.log
	$(SIM) main.hex obj/main.map test/scenarios/timeup.txt 48 > obj/timeup.log
	$(SIM) main.hex obj/main.map test/scenarios/orient.txt 18 > obj/orient.log
	@grep -h "^STAT PC\|^UART.*END" obj/full_run.log obj/events.log obj/timeup.log
	@grep -c "^CHECK" obj/orient.log

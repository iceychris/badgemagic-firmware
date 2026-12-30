# Tests for the WebAssembly animation runtime. Run from this directory:
#
#   make          host tests, built with the address and undefined behaviour sanitizers
#   make rv32     the same test as RV32IMAC code under QEMU, where it also measures
#                 executed instructions, memory and stack. Needs PREFIX (the RISC-V
#                 GCC, as for the firmware) and QEMU (a qemu-system-riscv32).

ROOT = ../..
WASM3_DIR = $(ROOT)/lib/wasm3/source
include $(ROOT)/src/wasm/wasm3.mk

BUILD = build
QEMU ?= qemu-system-riscv32
PREFIX ?= riscv-none-elf-

INCLUDES = -I$(WASM3_DIR) -I$(ROOT)/src/wasm
GLUE = $(addprefix $(ROOT)/src/wasm/, anim.c programs.c)
ARENA = $(ROOT)/src/wasm/arena.c
SANITIZE = -g -O1 -fsanitize=address,undefined

HOST_WASM3 = $(patsubst $(WASM3_DIR)/%.c, $(BUILD)/host/%.o, $(WASM3_SOURCES)) $(BUILD)/host/m3_core_wrap.o

.PHONY: host rv32 clean
host: $(BUILD)/anim_test $(BUILD)/oom_test $(BUILD)/fuzz_test
	$(BUILD)/anim_test
	$(BUILD)/oom_test
	$(BUILD)/fuzz_test

$(BUILD)/host/%.o: $(WASM3_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) -c $(SANITIZE) -w $(INCLUDES) $(WASM3_DEFS) $(WASM3_ALLOC) $< -o $@

$(BUILD)/host/m3_core_wrap.o: $(ROOT)/src/wasm/m3_core_wrap.c
	@mkdir -p $(dir $@)
	$(CC) -c $(SANITIZE) -w $(INCLUDES) $(WASM3_DEFS) $(WASM3_ALLOC) $< -o $@

# 64 bit pointers need about twice the arena of the badge
$(BUILD)/anim_test: $(HOST_WASM3) $(GLUE) $(ARENA) anim_test.c
	$(CC) $(SANITIZE) $(INCLUDES) $(WASM3_DEFS) -DARENA_BYTES=16384 $^ -o $@

# These two run on heap_arena.c in place of the arena
$(BUILD)/oom_test: $(HOST_WASM3) $(GLUE) heap_arena.c oom_test.c
	$(CC) $(SANITIZE) $(INCLUDES) $(WASM3_DEFS) $^ -o $@

$(BUILD)/fuzz_test: $(HOST_WASM3) $(GLUE) heap_arena.c fuzz_test.c
	$(CC) $(SANITIZE) $(INCLUDES) $(WASM3_DEFS) $^ -o $@

RV32_FLAGS = -march=rv32imac_zicsr -mabi=ilp32 -msmall-data-limit=8 -Os \
	-ffunction-sections -fdata-sections
RV32_WASM3 = $(patsubst $(WASM3_DIR)/%.c, $(BUILD)/rv32/%.o, $(WASM3_SOURCES)) $(BUILD)/rv32/m3_core_wrap.o
# What the firmware has: its stack reserve, and nothing from the C library's heap
HEAP_BYTES ?= 1024
STACK_BYTES ?= 3072

$(BUILD)/rv32/%.o: $(WASM3_DIR)/%.c
	@mkdir -p $(dir $@)
	$(PREFIX)gcc -c $(RV32_FLAGS) -w $(INCLUDES) $(WASM3_DEFS) $(WASM3_ALLOC) $< -o $@

$(BUILD)/rv32/m3_core_wrap.o: $(ROOT)/src/wasm/m3_core_wrap.c
	@mkdir -p $(dir $@)
	$(PREFIX)gcc -c $(RV32_FLAGS) -w $(INCLUDES) $(WASM3_DEFS) $(WASM3_ALLOC) $< -o $@

$(BUILD)/anim_test.elf: $(RV32_WASM3) $(GLUE) $(ARENA) anim_test.c rv32/measure.c rv32/start.S
	$(PREFIX)gcc $(RV32_FLAGS) $(INCLUDES) $(WASM3_DEFS) $(EXTRA) $^ -nostartfiles -T rv32/link.ld \
		-Wl,--defsym=HEAP_BYTES=$(HEAP_BYTES) -Wl,--defsym=STACK_BYTES=$(STACK_BYTES) \
		-Wl,--gc-sections -Wl,-Map=$(BUILD)/anim_test.map \
		--specs=nano.specs --specs=nosys.specs -o $@

rv32: $(BUILD)/anim_test.elf
	$(QEMU) -machine virt -bios none -nographic -icount shift=0 \
		-semihosting-config enable=on,target=native -kernel $<

clean:
	rm -rf $(BUILD)

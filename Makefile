# field-vm — one-command targets (see README.md).
#   make build          build the converted VM (Linux/gcc here;
#                       Windows commands are in the README)
#   make baseline       build the pristine upstream VM
#   make convert-check  layer integrity + converted build smoke check
#   make battery        the full counted check battery (parallel)
#   make agent-demo     a scripted agent-protocol session
#   make gui            launch the FIELD LOOM desktop GUI (gui/)
#   make clean

CC      ?= gcc
CFLAGS  ?= -O2 -std=c99 -Wall -Wextra -Wno-unused-parameter
SRC      = field-vm/src
BUILD    = build
PRISTINE = pristine/mini-rv32ima/mini-rv32ima

VM_SRCS = $(SRC)/main.c $(SRC)/agent.c $(SRC)/memtool.c $(SRC)/vm_session.c \
          $(SRC)/x64_session.c $(SRC)/syscore/sys_session.c $(SRC)/field_gpu.c \
          $(SRC)/field_memory.c $(SRC)/fjson.c $(SRC)/sha256.c $(SRC)/md5.c \
          $(SRC)/diagnose.c $(SRC)/shim_posix.c

# Vendored blink (x86_64 core): upstream sources under src/blink/, built
# with blink's own flags at -O1. The three upstream main() files are not
# part of the tree, and the TUI/BIOS-display files (bios.c, cga.c, mda.c)
# plus the JIT flush unit (jitflush.c — the JIT is disabled in this
# tree) are not compiled: they exist only for blinkenlights' display,
# which the embedded core does not have (see
# reports/x86_64-core-evaluation.md).
BLINK_SRCS = $(filter-out $(SRC)/blink/bios.c $(SRC)/blink/cga.c $(SRC)/blink/mda.c $(SRC)/blink/jitflush.c,$(wildcard $(SRC)/blink/*.c))
BLINK_OBJS = $(patsubst $(SRC)/blink/%.c,$(BUILD)/blink/%.o,$(BLINK_SRCS))
BLINK_CFLAGS = -std=gnu11 -O1 -fno-common -fpie -pthread -D_GNU_SOURCE \
               -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_DARWIN_C_SOURCE \
               -D_FILE_OFFSET_BITS=64 -w

.PHONY: build baseline convert-check battery agent-demo clean bochs-sys bochs-stock gui

build: $(BUILD)/field-vm $(BUILD)/bochs-sys/bochs

# The x86_64 SYSTEM core (Bochs 3.1, converted in field-vm/src/bochs/):
# configured once into build/bochs-sys-build/ with the fieldvm
# instrumentation, then built with the host C++ toolchain. The
# pristine stock build (for the byte-identity baseline) is the
# same tree at pristine/bochs-3.1/ configured without the
# instrumentation into build/bochs-stock-build/.
BOCHS_JOBS ?= 4

$(BUILD)/bochs-sys/bochs: $(SRC)/bochs/memory/memory.cc $(SRC)/bochs/memory/memory_stub.cc $(SRC)/bochs/memory/misc_mem.cc $(SRC)/bochs/memory/memory-bochs.h $(SRC)/bochs/memory/fieldvm_sys.h $(SRC)/bochs/instrument/fieldvm/instrument.cc $(SRC)/bochs/instrument/fieldvm/Makefile.in $(SRC)/field_memory.c $(SRC)/field_memory.h $(SRC)/fjson.c $(SRC)/sha256.c
	mkdir -p $(BUILD)/bochs-sys-build
	cd $(BUILD)/bochs-sys-build && \
	  test -f config.h || ../../$(SRC)/bochs/configure --enable-x86-64 --enable-pci \
	    --with-nogui --disable-debugger --enable-cpu-level=6 \
	    --enable-instrumentation=instrument/fieldvm > configure.log 2>&1
	cd $(BUILD)/bochs-sys-build && \
	  grep -q field_memory.o instrument/fieldvm/Makefile 2>/dev/null || \
	  ./config.status > /dev/null 2>&1
	$(MAKE) -C $(BUILD)/bochs-sys-build -j$(BOCHS_JOBS) bochs
	mkdir -p $(BUILD)/bochs-sys
	cp $(BUILD)/bochs-sys-build/bochs $@

bochs-sys: $(BUILD)/bochs-sys/bochs

$(BUILD)/bochs-stock/bochs: pristine/bochs-3.1/configure
	mkdir -p $(BUILD)/bochs-stock-build
	cd $(BUILD)/bochs-stock-build && \
	  test -f config.h || ../../pristine/bochs-3.1/configure --enable-x86-64 --enable-pci \
	    --with-nogui --disable-debugger --enable-cpu-level=6 > configure.log 2>&1
	$(MAKE) -C $(BUILD)/bochs-stock-build -j$(BOCHS_JOBS) bochs
	mkdir -p $(BUILD)/bochs-stock
	cp $(BUILD)/bochs-stock-build/bochs $@

bochs-stock: $(BUILD)/bochs-stock/bochs

$(BUILD)/blink/%.o: $(SRC)/blink/%.c $(SRC)/blink/fieldvm_hooks.h
	mkdir -p $(BUILD)/blink
	$(CC) $(BLINK_CFLAGS) -I$(SRC) -c -o $@ $<

# Zydis 4.1.1 (amalgamated, MIT, src/zydis/ — stage 5 combine):
# the disasm trace/diagnose tool. C11, compiled once, called only
# from the protocol's disasm command — never in a core hot path.
$(BUILD)/zydis/Zydis.o: $(SRC)/zydis/Zydis.c $(SRC)/zydis/Zydis.h
	mkdir -p $(BUILD)/zydis
	$(CC) -std=gnu11 -O1 -w -I$(SRC)/zydis -c -o $@ $(SRC)/zydis/Zydis.c

$(BUILD)/disasm.o: $(SRC)/disasm.c $(SRC)/disasm.h $(SRC)/zydis/Zydis.h
	mkdir -p $(BUILD)
	$(CC) -std=gnu11 -O1 -Wall -I$(SRC) -c -o $@ $(SRC)/disasm.c

$(BUILD)/field-vm: $(VM_SRCS) $(BLINK_OBJS) $(BUILD)/disasm.o $(BUILD)/zydis/Zydis.o $(SRC)/field_layer_v2_marker
	mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -I$(SRC) -o $@ $(VM_SRCS) $(BLINK_OBJS) $(BUILD)/disasm.o $(BUILD)/zydis/Zydis.o -lm -pthread -lz

# The byte-identical layer lives beside the C adapter; its presence
# is part of the build contract (the battery verifies the md5s).
$(SRC)/field_layer_v2_marker:
	@test -f field-vm/field_layer_v2/field_layer.py || \
		{ echo "field_layer_v2 missing next to the sources"; exit 1; }
	@touch $@

baseline: $(BUILD)/mini-rv32ima-baseline

$(BUILD)/mini-rv32ima-baseline: $(PRISTINE)/mini-rv32ima.c
	mkdir -p $(BUILD)
	$(CC) -O2 -Wall -o $@ $(PRISTINE)/mini-rv32ima.c -lm

convert-check: build
	python3 checks/check_layer.py

battery: build baseline bochs-stock
	python3 checks/run_battery.py

agent-demo: build
	python3 checks/agent_demo.py

# The desktop GUI drives the same agent protocol; it needs the
# built binary (it says so plainly in its diagnosis panel if the
# binary is missing, so this target does not force a build).
gui:
	python3 gui/field_loom_gui.py

clean:
	rm -rf $(BUILD)

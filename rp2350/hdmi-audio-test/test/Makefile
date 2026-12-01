# Host test of the stream the firmware makes: `make -C rp2350/hdmi-audio-test/test`.
CC ?= cc
CFLAGS = -O2 -g -Wall -Wextra -Wno-unused-parameter -std=gnu11 -I../src
SRC = check.c ../src/hdmi_packet.c ../src/hdmi_line.c ../src/scanout.c

check: build/check build/check-nodouble
	build/check
	build/check-nodouble

build/check: $(SRC) ../src/*.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(SRC)

# the same with each pixel written twice into the row instead of repeated by the expander
build/check-nodouble: $(SRC) ../src/*.h
	@mkdir -p build
	$(CC) $(CFLAGS) -DSCANOUT_EXPANDER_DOUBLES=0 -o $@ $(SRC)

clean:
	rm -rf build
.PHONY: check clean

# Instruction counts of the per-line work on an emulated Cortex-M3: see bench.c.
ARMCC ?= arm-none-eabi-gcc
QEMU  ?= qemu-system-arm
build/bench.elf: bench.c bench_start.c bench.ld ../src/*.c ../src/*.h
	@mkdir -p build
	$(ARMCC) -mcpu=cortex-m3 -mthumb -O2 -std=gnu11 -I../src --specs=nano.specs --specs=nosys.specs \
	    -nostartfiles -T bench.ld -Wl,--gc-sections -Wl,--no-warn-rwx-segments -o $@ \
	    bench_start.c bench.c ../src/scanout.c ../src/hdmi_line.c ../src/hdmi_packet.c

bench: build/bench.elf
	$(QEMU) -M mps2-an385 -nographic -semihosting-config enable=on,target=native -icount shift=0 -kernel $<
.PHONY: bench

CFLAGS = -std=c99 -W -Wall -O3 -ffast-math
# CFLAGS += -g -fsanitize=address
WASM_CC = clang
WASM_CFLAGS = --target=wasm32 -std=c99 -W -Wall -O3 -ffreestanding -nostdlib -mbulk-memory
WASM_LDFLAGS = -Wl,--no-entry -Wl,--max-memory=4294967296 -Wl,-z,stack-size=1048576

.PHONY: all test check wasm clean

all: encode decode

test: encode decode
	./encode input.pnm - | ./decode - output.pnm
	compare -verbose -metric PSNR input.pnm output.pnm /dev/null ; true

check: encode decode dwt.wasm
	./encode smpte.pnm check.dwt
	./decode check.dwt check.pnm
	tail -c 230400 smpte.pnm > check.ref
	tail -c 230400 check.pnm | cmp check.ref -
	node check.mjs smpte.pnm check.dwt check.pnm 0 -1
	head -c 8 check.dwt > check.cut
	! ./decode check.cut check.pnm
	! ./encode smpte.pnm check.cut 8
	./encode smpte.pnm check.dwt 4096
	./decode check.dwt check.pnm
	node check.mjs smpte.pnm check.dwt check.pnm 4096 -1
	./decode check.dwt check.pnm 4800
	node check.mjs smpte.pnm check.dwt check.pnm 4096 4800
	rm -f check.dwt check.pnm check.ref check.cut
	@echo "all checks passed"

wasm: dwt.wasm

dwt.wasm: wasm.c *.h
	$(WASM_CC) $(WASM_CFLAGS) $(WASM_LDFLAGS) $< -o $@

%: %.c *.h
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f encode decode dwt.wasm check.dwt check.pnm check.ref check.cut


CFLAGS = -std=c99 -W -Wall -O3 -ffast-math
# CFLAGS += -g -fsanitize=address

all: encode decode

test: encode decode
	./encode input.pnm - | ./decode - output.pnm
	compare -verbose -metric PSNR input.pnm output.pnm /dev/null ; true

check: encode decode
	./encode smpte.pnm check.dwt
	./decode check.dwt check.pnm
	tail -c 230400 smpte.pnm > check.ref
	tail -c 230400 check.pnm | cmp check.ref -
	./encode smpte.pnm check.dwt 4096
	./decode check.dwt check.pnm
	./decode check.dwt check.pnm 4800
	rm -f check.dwt check.pnm check.ref
	@echo "all checks passed"

%: %.c *.h
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f encode decode check.dwt check.pnm check.ref


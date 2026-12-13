# Test unitari del nucleo portabile (eseguibili su Linux con gcc).
CC = gcc

test:
	@mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -o build/test_core tests/test_core.c core/dib0700.c core/dib0700_fw.c core/chipid.c
	./build/test_core firmware/dvb-usb-dib0700-1.20.fw

xbtprobe:
	$(MAKE) -C tools/xbtprobe package

clean:
	rm -rf build
	$(MAKE) -C tools/xbtprobe clean

.PHONY: test xbtprobe clean

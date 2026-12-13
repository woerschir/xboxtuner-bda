# Cross-compilazione con mingw-w64 (Linux) oppure MSYS2/mingw su Windows.
WINCC   ?= x86_64-w64-mingw32-gcc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra -Werror
LDFLAGS ?= -static
LIBS     = -lwinusb -lsetupapi

ROOT  = ../..
SRCS  = main.c hal_winusb.c $(ROOT)/core/dib0700.c $(ROOT)/core/dib0700_fw.c $(ROOT)/core/chipid.c
OUT   = bin/xbtprobe.exe
PKG   = bin/xbtprobe-fase1

all: $(OUT)

$(OUT): $(SRCS) hal_winusb.h $(wildcard $(ROOT)/core/*.h)
	@mkdir -p bin
	$(WINCC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRCS) $(LIBS)

package: $(OUT)
	rm -rf $(PKG) $(PKG).zip
	mkdir -p $(PKG)
	cp $(OUT) README.md $(ROOT)/firmware/dvb-usb-dib0700-1.20.fw $(ROOT)/firmware/LICENSE.dib0700 $(PKG)/
	cd bin && zip -q -r xbtprobe-fase1.zip xbtprobe-fase1 && rm -rf xbtprobe-fase1

clean:
	rm -rf bin

.PHONY: all package clean

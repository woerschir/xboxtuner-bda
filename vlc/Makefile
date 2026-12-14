# Plugin di accesso per VLC 3.0.x (Windows x64), cross-compilato con mingw-w64.
# VLC 3.0 per Windows usa msvcrt, come il mingw-w64 predefinito.
WINCC   ?= x86_64-w64-mingw32-gcc
DLLTOOL ?= x86_64-w64-mingw32-dlltool
ROOT     = ..
B        = build
CFLAGS   = -std=gnu99 -O2 -Wall -Wextra -Werror -D_WIN32_WINNT=0x0601 -Isdk/include
LDFLAGS  = -shared -static-libgcc -Wl,--exclude-all-symbols -Wl,--dynamicbase -Wl,--nxcompat
LIBS     = $(B)/libvlccore.a -lwinusb -lsetupapi -lws2_32
CORE     = dib0700.c dib0700_fw.c chipid.c mn88472.c tda18250.c frontend.c sha256.c
SRCS     = xbt_access.c $(ROOT)/tools/xbtprobe/hal_winusb.c $(addprefix $(ROOT)/core/,$(CORE))
VER      = $(shell sed -n 's/.*XBT_VLC_VERSION "\(.*\)"/\1/p' xbt_access.c)
OUT      = bin/libxboxtuner_plugin.dll
PKG      = bin/xboxtuner-vlc-$(VER)

all: $(OUT)

sdk/include/vlc_common.h:
	./fetch-sdk.sh

$(B)/libvlccore.a: libvlccore.def
	@mkdir -p $(B)
	$(DLLTOOL) -d $< -l $@

$(OUT): sdk/include/vlc_common.h $(B)/libvlccore.a $(SRCS) $(wildcard $(ROOT)/core/*.h)
	@mkdir -p bin
	$(WINCC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRCS) $(LIBS)

package: $(OUT)
	rm -rf $(PKG) $(PKG).zip
	mkdir -p $(PKG)
	cp $(OUT) README.md install.ps1 $(ROOT)/firmware/dvb-usb-dib0700-1.20.fw \
	   $(ROOT)/firmware/LICENSE.dib0700 $(PKG)/
	cd bin && zip -q -r $(notdir $(PKG)).zip $(notdir $(PKG)) && rm -rf $(notdir $(PKG))
	@ls -l $(PKG).zip

clean:
	rm -rf $(B) bin

.PHONY: all package clean

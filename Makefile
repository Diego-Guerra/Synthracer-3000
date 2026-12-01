TARGET = SynthPlayer
OBJS = src/main.o src/config.o src/audio.o src/media.o src/world.o src/render.o prx/volmon.o

INCDIR = third_party src
CFLAGS = -O2 -G0 -Wall -Wextra -Wno-unused-parameter -std=gnu99 -I$(shell psp-config --psp-prefix)/include/freetype2
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

LIBDIR =
LDFLAGS =
LIBS = -lpspgu -lpspgum -lpspaudio -lpsppower -lpspusb -lpspusbstor -lpspkubridge -lfreetype -lpng -lz -lbz2 -lm

EXTRA_TARGETS = volmon.prx EBOOT.PBP
EXTRA_CLEAN = prx_clean
PSP_EBOOT_TITLE = Synthracer 3000
PSP_EBOOT_ICON = ICON0.PNG
PSP_EBOOT_PIC0 = PIC0.PNG
PSP_EBOOT_PIC1 = PIC1.PNG
ifneq ($(wildcard ICON1.PMF),)
PSP_EBOOT_ICON1 = ICON1.PMF
endif
ifneq ($(wildcard SND0.AT3),)
PSP_EBOOT_SND0 = SND0.AT3
endif

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

volmon.prx: prx/main.c prx/volmon.exp prx/Makefile
	$(MAKE) -C prx
	cp prx/volmon.prx volmon.prx

prx/volmon.S: prx/volmon.exp
	psp-build-exports -s prx/volmon.exp
	mv -f volmon.S prx/volmon.S

prx_clean:
	$(MAKE) -C prx clean
	rm -f volmon.prx prx/volmon.S prx/volmon.o

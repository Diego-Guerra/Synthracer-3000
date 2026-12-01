TARGET = volmon
OBJS = main.o volmon_exports.o

USE_KERNEL_LIBS = 1

INCDIR =
CFLAGS = -O2 -G0 -Wall -Wextra -Wno-unused-parameter -fno-pic
CXXFLAGS = $(CFLAGS)
ASFLAGS = $(CFLAGS)

LIBS = -lpspsystemctrl_kernel

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build_prx.mak

volmon_exports.c: volmon.exp
	psp-build-exports -b $< > $@

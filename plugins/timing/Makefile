TARGET = blue-flame-timing
OBJS = timing.o wake_probe.o
BUILD_PRX = 1
USE_KERNEL_LIBC = 1
USE_KERNEL_LIBS = 1
PSP_FW_VERSION = 661
PRX_EXPORTS = exports.exp
LDFLAGS = -nostartfiles
LIBS = -lpspsystemctrl_kernel -lgcc
CFLAGS = -Os -G0 -Wall -Wextra -Werror -std=gnu11 -fno-strict-aliasing
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

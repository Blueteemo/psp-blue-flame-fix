TARGET = blue-flame-iso-transition
OBJS = transition.o page_gate.o
BUILD_PRX = 1
USE_KERNEL_LIBC = 1
USE_KERNEL_LIBS = 1
PSP_FW_VERSION = 661
PRX_EXPORTS = exports.exp
CFLAGS = -Os -G0 -Wall -Wextra -Werror -std=gnu11
LDFLAGS = -nostartfiles
LIBS = -lpspsystemctrl_kernel -lgcc
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

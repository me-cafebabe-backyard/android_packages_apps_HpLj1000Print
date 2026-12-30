# SPDX-FileCopyrightText: The LineageOS Project
# SPDX-License-Identifier: Apache-2.0

CC ?= cc
CFLAGS ?= -O2 -g -Wall -Wextra -Werror
CPPFLAGS += -Iliblj1000 -Ithird_party/jbigkit
LDLIBS_USB = -lusb-1.0

LIB_SRCS = \
	liblj1000/paper.c \
	liblj1000/raster.c \
	liblj1000/jbig_wrap.c \
	liblj1000/pjl.c \
	liblj1000/zjs.c \
	liblj1000/printer.c \
	third_party/jbigkit/jbig.c \
	third_party/jbigkit/jbig_ar.c

HOST_SRCS = $(LIB_SRCS) liblj1000/usb_libusb.c host/lj1000_print.c
TEST_SRCS = $(LIB_SRCS) tests/test_lj1000.c

.PHONY: all test clean

all: host/lj1000-print tests/test_lj1000

host/lj1000-print: $(HOST_SRCS)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $(HOST_SRCS) $(LDLIBS_USB)

tests/test_lj1000: $(TEST_SRCS)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $(TEST_SRCS)

test: tests/test_lj1000
	./tests/test_lj1000

clean:
	rm -f host/lj1000-print tests/test_lj1000

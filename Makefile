CROSS_COMPILE ?= arm-linux-gnueabihf-
CC := $(CROSS_COMPILE)gcc
STRIP := $(CROSS_COMPILE)strip
CFLAGS ?= -O2 -Wall -Wextra
STATIC ?= 1

ifeq ($(STATIC),1)
LDFLAGS += -static
endif

TARGET := mini210s-test

.PHONY: all clean install

all: $(TARGET)

$(TARGET): mini210s-test.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<
	$(STRIP) $@

install: $(TARGET)
	install -D -m 0755 $(TARGET) $(DESTDIR)/usr/bin/$(TARGET)

clean:
	rm -f $(TARGET) *.o

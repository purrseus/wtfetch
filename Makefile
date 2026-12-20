UNAME_S  := $(shell uname -s)

CC       ?= cc
CFLAGS   ?= -O3
CFLAGS   += -std=c11 -Wall -Wextra -Iinclude

ifeq ($(UNAME_S),Darwin)
  LDFLAGS += -framework CoreFoundation -framework IOKit
else ifeq ($(UNAME_S),Linux)
  CFLAGS  += -D_GNU_SOURCE
else
  $(error wtfetch supports only macOS and Linux)
endif

SRC      := src/main.c src/sysinfo.c
BIN      := wtfetch
PREFIX   ?= /usr/local

.PHONY: all clean install uninstall run

all: $(BIN)

$(BIN): $(SRC) include/*.h
	$(CC) $(CFLAGS) $(SRC) -o $(BIN) $(LDFLAGS)

run: $(BIN)
	./$(BIN)

install: $(BIN)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(BIN) $(DESTDIR)$(PREFIX)/bin/$(BIN)

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(BIN)

clean:
	rm -f $(BIN)

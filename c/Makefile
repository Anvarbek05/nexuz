# Build:  make          (needs a C compiler: gcc, clang or MinGW)   ->  ../bin/nexoffice
# Check:  make asan     (a slower build that stops on any memory mistake; the tests use it)
CC     ?= cc
CFLAGS ?= -O2
WARN    = -std=c99 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
SRC     = main.c buf.c xml.c deflate.c zip.c docx.c xlsx.c pptx.c
OUT     = ../bin/nexoffice

all: $(OUT)

$(OUT): $(SRC) $(wildcard *.h)
	mkdir -p ../bin
	$(CC) $(CFLAGS) $(WARN) -D_POSIX_C_SOURCE=200809L -o $@ $(SRC)

asan: $(SRC) $(wildcard *.h)
	mkdir -p ../bin
	$(CC) -O1 -g $(WARN) -fsanitize=address,undefined -fno-sanitize-recover=all -D_POSIX_C_SOURCE=200809L -o ../bin/nexoffice-asan $(SRC)

clean:
	rm -f ../bin/nexoffice ../bin/nexoffice.exe ../bin/nexoffice-asan

.PHONY: all asan clean

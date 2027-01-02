CC      ?= cc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra
SRC      = src/main.c src/touchstone.c src/fft.c src/analyze.c
HDR      = src/tsa.h

all: build/tsa

build/tsa: $(SRC) $(HDR)
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(SRC) -lm

build/gen_fixture: tests/gen_fixture.c
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/gen_fixture.c -lm

test: build/tsa build/gen_fixture
	sh tests/run_tests.sh

clean:
	rm -rf build tests/fixture.s2p tests/expected.txt tests/metrics.csv \
		tests/tdr.csv tests/plot.svg

.PHONY: all test clean
autonomy:
	sh autonomy/run.sh

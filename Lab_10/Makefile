.PHONY: all clean build prog

IPECMD ?= ipecmd
HEX ?= $(abspath $(firstword $(wildcard build/*.hex)))
TOOLCHAIN ?= $(abspath ../PIC18F46K22.cmake)

all: build

build:
	cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$(TOOLCHAIN)"
	cmake --build build --parallel

clean: 
	rm -rf build

prog: build
	@test -n "$(HEX)" || (echo "No hex file found in build/. Pass one with: make prog HEX=/path/to/file.hex" >&2; exit 1)
	@test -f "$(HEX)" || (echo "Hex file not found: $(HEX)" >&2; exit 1)
	$(IPECMD) -P18F46K22 -TPPKOB4 -OK -OL -M -F"$(HEX)"
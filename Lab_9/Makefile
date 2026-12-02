.PHONY: all build clean test

all: build

build:
	$(MAKE) -C Part_1 build
	$(MAKE) -C Part_2 build
	$(MAKE) -C Part_3 build
	$(MAKE) -C Part_4 build
	$(MAKE) -C Part_5 build

clean:
	$(MAKE) -C Part_1 clean
	$(MAKE) -C Part_2 clean
	$(MAKE) -C Part_3 clean
	$(MAKE) -C Part_4 clean
	$(MAKE) -C Part_5 clean

test:
	../tests/run_host_tests.sh

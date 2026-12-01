FQBN = esp32:esp32:lolin_s2_mini:PartitionScheme=no_ota
PORT ?= $(firstword $(wildcard /dev/cu.usbmodem*))

.PHONY: test build upload

test:
	@mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -o build/test_core test/test_core.cpp
	./build/test_core

build:
	arduino-cli compile --fqbn $(FQBN) --build-path build/sketch .

upload: build
	arduino-cli upload --fqbn $(FQBN) --build-path build/sketch -p $(PORT) .

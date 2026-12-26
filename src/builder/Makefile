BUILD_DIR = build
FLAME_DIR = $(BUILD_DIR)/flame
# interpreter qcpy_connect is built for, the repo venv by default
PYTHON ?= $(abspath ../../../env/bin/python)

all: build

configure:
	conan install . --output-folder=$(BUILD_DIR) --build=missing

build_release: configure
	cmake -G Ninja -S . -B $(BUILD_DIR) -DCMAKE_TOOLCHAIN_FILE=$(BUILD_DIR)/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Release -DPython3_EXECUTABLE=$(PYTHON)
	cmake --build $(BUILD_DIR)

build_debug: configure
	cmake -G Ninja -S . -B $(BUILD_DIR) -DCMAKE_TOOLCHAIN_FILE=$(BUILD_DIR)/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Debug -DPython3_EXECUTABLE=$(PYTHON)

	cmake --build $(BUILD_DIR)

test: build_debug
	ctest --output-on-failure
	ctest --output-on-failure --test-dir build

build_flame: configure
	cmake -G Ninja -S . -B $(BUILD_DIR) -DCMAKE_TOOLCHAIN_FILE=$(BUILD_DIR)/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Flame -DPython3_EXECUTABLE=$(PYTHON)
	cmake --build $(BUILD_DIR)

flame: build_flame
	rm -rf $(FLAME_DIR)
	mkdir -p $(FLAME_DIR)
	PYTHONPATH=$(abspath ../../..) perf record -F 4999 --call-graph fp -o $(FLAME_DIR)/perf.data -- \
		$(PYTHON) perf/benchmark.py --qcpy-only --no-plot --qubit-max 25 --trials 25
	perf script -i $(FLAME_DIR)/perf.data -F comm,pid,tid,time,ip,sym,dso | stackcollapse-perf.pl --tid > $(FLAME_DIR)/stacks.folded
	$(PYTHON) perf/flamegraphs.py $(FLAME_DIR)/stacks.folded $(FLAME_DIR) --flamegraph flamegraph.pl

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all configure build build_flame flame clean


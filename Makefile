CXX ?= g++
CXXFLAGS ?= -O3 -std=c++17
ifeq ($(shell uname -m),x86_64)
SIMD ?= -mavx2 -mfma -mf16c
endif
all: z3run z3check
z3run: src/z3run_linux.cpp src/ztab.h src/codec.h src/codec4.h src/codec5.h
	$(CXX) $(CXXFLAGS) $(SIMD) $< -o $@ -pthread
z3check: src/z3check.cpp src/ztab.h src/codec.h src/codec4.h src/codec5.h
	$(CXX) $(CXXFLAGS) $< -o $@ -pthread
test: all
	sh tests/run.sh ./z3check ./z3run
clean:
	rm -f z3run z3check
.PHONY: all test clean

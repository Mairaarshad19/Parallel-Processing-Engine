# Parallel Processing Engine - build file
#
#   make          release build  -> ./ppe
#   make debug    debug build with sanitizers -> ./ppe_debug
#   make test     build and run scripts/run_tests.sh
#   make clean    remove build output

CXX      ?= g++
SRCS     := $(wildcard src/*.cpp)
HDRS     := $(wildcard src/*.h)
LDLIBS   := -pthread -lrt

REL_FLAGS := -std=c++17 -O2 -Wall -Wextra -pthread
DBG_FLAGS := -std=c++17 -g -O0 -Wall -Wextra -fsanitize=address,undefined -pthread

REL_OBJS := $(SRCS:src/%.cpp=build/release/%.o)
DBG_OBJS := $(SRCS:src/%.cpp=build/debug/%.o)

.PHONY: all debug test clean

all: ppe

ppe: $(REL_OBJS)
	$(CXX) $(REL_FLAGS) -o $@ $^ $(LDLIBS)

build/release/%.o: src/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(REL_FLAGS) -c $< -o $@

debug: ppe_debug

ppe_debug: $(DBG_OBJS)
	$(CXX) $(DBG_FLAGS) -o $@ $^ $(LDLIBS)

build/debug/%.o: src/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(DBG_FLAGS) -c $< -o $@

test: ppe
	bash scripts/run_tests.sh

clean:
	rm -rf build ppe ppe_debug

CXX ?= c++
CXXFLAGS ?= -std=c++20 -Wall -Wextra -Werror -O2 -Iinclude
SAN_CXXFLAGS ?= -std=c++20 -Wall -Wextra -Werror -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude

CORE_SRCS = src/dungeon.cpp src/fov_path.cpp src/engine.cpp src/ansi_ui.cpp
BIN_SRCS = $(CORE_SRCS) src/main.cpp
TEST_SRCS = $(CORE_SRCS) tests/test_main.cpp

.PHONY: all test sanitize clean

all: build/roguelike

build/roguelike: $(BIN_SRCS) include/roguelike.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(BIN_SRCS) -o build/roguelike

test: $(TEST_SRCS) include/roguelike.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(TEST_SRCS) -o build/test_roguelike
	./build/test_roguelike

sanitize: $(TEST_SRCS) include/roguelike.hpp
	@mkdir -p build
	$(CXX) $(SAN_CXXFLAGS) $(TEST_SRCS) -o build/test_roguelike_san
	./build/test_roguelike_san

clean:
	rm -rf build *.o *.dSYM *.ppm *.bmp

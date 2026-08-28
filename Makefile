# ============================================================================
# Makefile for MiniDB
#
# Usage:
#   make          - build the minidb (.exe on Windows) binary
#   make run      - build (if needed) and launch the REPL
#   make clean    - remove build artifacts and the binary
#
# Works with:
#   - GNU Make + g++ on Linux / macOS
#   - mingw32-make + g++ (MinGW-w64) on Windows
# ============================================================================

CXX      := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Iinclude
SRC_DIR  := src
BUILD_DIR:= build

SOURCES  := $(wildcard $(SRC_DIR)/*.cpp)
OBJECTS  := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SOURCES))

# Detect Windows (mingw32-make sets OS=Windows_NT) to pick the right
# executable extension, RM command, and directory-creation command.
ifeq ($(OS),Windows_NT)
    TARGET   := minidb.exe
    RM       := del /Q
    MKDIR    := if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
    RMDIR    := rmdir /S /Q
    FIXPATH   = $(subst /,\,$1)
else
    TARGET   := minidb
    RM       := rm -f
    MKDIR    := mkdir -p $(BUILD_DIR)
    RMDIR    := rm -rf
    FIXPATH   = $1
endif

# Objects needed by bench.cpp: everything except main.o (bench.cpp has its
# own main()).
BENCH_OBJECTS := $(filter-out $(BUILD_DIR)/main.o,$(OBJECTS))
BENCH_BIN     := $(if $(filter Windows_NT,$(OS)),bench.exe,bench_bin)

.PHONY: all run bench clean

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJECTS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR):
	$(MKDIR)

run: all
	./$(TARGET)

bench: $(BENCH_BIN)
	./$(BENCH_BIN)

$(BENCH_BIN): bench.cpp $(BENCH_OBJECTS)
	$(CXX) $(CXXFLAGS) -o $@ bench.cpp $(BENCH_OBJECTS)

clean:
ifeq ($(OS),Windows_NT)
	-$(RMDIR) "$(BUILD_DIR)" 2>nul
	-$(RM) "$(TARGET)" 2>nul
	-$(RM) "$(BENCH_BIN)" 2>nul
else
	-$(RMDIR) $(BUILD_DIR)
	-$(RM) $(TARGET)
	-$(RM) $(BENCH_BIN)
endif

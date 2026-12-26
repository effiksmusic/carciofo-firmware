# Project Name
TARGET = waon

# Sources
CPP_SOURCES = waon.cpp

# Library Locations: v9.0.0 is the first libDaisy that detects the Seed3.
LIBDAISY_DIR = ../../lib/libDaisy-v9

# Core location, and generic Makefile.
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile

# The sound engine and the controls, tested on the computer.
.PHONY: test
test:
	mkdir -p $(BUILD_DIR)
	c++ -std=c++14 -Wall -Wextra -O2 -I. test/engine_test.cpp -o $(BUILD_DIR)/engine_test
	$(BUILD_DIR)/engine_test

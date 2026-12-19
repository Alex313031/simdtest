# Copyright (c) 2026 Alex313031

# GNU Makefile for building simdtest under MinGW.
#
#   make                     32 bit Release build
#   make BUILDTYPE=Debug     32 bit Debug build
#   make ARCH=x86_64         64 bit build
#
# Each build has its own directory, so they don't mix and switching between
# them needs no `make clean`:
#
#   out/<x86|x64>/<Debug|Release>/simdtest_<x86|x64>[_debug].exe
#   out/<x86|x64>/<Debug|Release>/obj/     the objects

# Target architecture: i686 or x86_64
ARCH     ?= i686

# Compiler and tools
CC       := $(ARCH)-w64-mingw32-gcc
CXX      := $(ARCH)-w64-mingw32-g++
LD       := $(ARCH)-w64-mingw32-g++
RC       := $(ARCH)-w64-mingw32-windres
# src/asm/ is in MASM syntax: UASM, Asmc or JWasm
ASM      ?= uasm

# Build type: choose Debug or Release
# Default is Release
BUILDTYPE ?= Release

# Targets
NAME     := simdtest
ifeq ($(ARCH), i686)
CPU      := x86
else ifeq ($(ARCH), x86_64)
CPU      := x64
else
$(error ARCH must be i686 or x86_64, not "$(ARCH)")
endif
# Output directory: one per architecture and build type
OUT_ROOT := out
OUT_DIR  := $(OUT_ROOT)/$(CPU)/$(BUILDTYPE)
# Where the objects go
OBJ_DIR  := $(OUT_DIR)/obj
# A debug build is named as such, like the GN build's, so that a copied out
# .exe can't pass for the release one.
TARGET   := $(OUT_DIR)/simdtest_$(CPU)
ifeq ($(BUILDTYPE), Debug)
TARGET   := $(TARGET)_debug
endif
TARGET   := $(TARGET).exe

# Directories
SRC_DIR  := src
ASM_DIR  := $(SRC_DIR)/asm

# Automatically discover source files
HEADERS  := $(wildcard $(SRC_DIR)/*.h $(ASM_DIR)/*.h)
SRC_CPP  := $(wildcard $(SRC_DIR)/*.cc)
SRC_RC   := $(wildcard $(SRC_DIR)/*.rc)
SRC_ASM  := $(wildcard $(ASM_DIR)/*.asm)

# Objects
OBJ_CPP  := $(SRC_CPP:$(SRC_DIR)/%.cc=$(OBJ_DIR)/%.o)
OBJ_RC   := $(SRC_RC:$(SRC_DIR)/%.rc=$(OBJ_DIR)/%.res)
OBJ_ASM  := $(SRC_ASM:$(ASM_DIR)/%.asm=$(OBJ_DIR)/asm/%.o)

# Compiler flags #
DEFINES  := -DUNICODE -D_UNICODE -D_WINDOWS -DWINVER=0x0500 -D_WIN32_WINNT=0x0500 -D_WIN64_WINNT=0x0502 -D_WIN32_IE=0x501
# Project-specific include dirs
INCLUDE_DIRS = -Isrc -Isrc/asm
# Show all errors, compile everything static, ensure src dir is included, -municode
# since this is a GUI windows app
CFLAGS   := $(DEFINES) -Wall -Wunused-function -static-libgcc -municode -finput-charset=UTF-8 -fexec-charset=UTF-8 -MMD -MP $(INCLUDE_DIRS)

# March flags. The C++ side has to run on anything in order to report that the
# CPU can't run the rest, so keep it at the lowest baseline: no SSE on 32 bit.
ifeq ($(ARCH), i686)
SIMDFLAGS = -march=i586 -mfpmath=387 -mno-mmx -mno-fxsr -mno-sse
SUBSYSTEM = 5.00
ASMFLAGS  = -coff
else
SIMDFLAGS = -mfpmath=sse -mmmx -mfxsr -msse -msse2
SUBSYSTEM = 5.02
ASMFLAGS  = -coff -win64
endif

# Compiler optimization and architecture flags
ifeq ($(BUILDTYPE), Release)
CFLAGS   += -O2 -g0 -s $(SIMDFLAGS) -DNDEBUG -D_NDEBUG
endif
ifeq ($(BUILDTYPE), Debug)
CFLAGS   += -Og -g2 $(SIMDFLAGS) -DDEBUG -D_DEBUG
endif

# C++ only flags
CXXFLAGS := $(CFLAGS) -std=c++17 -static-libstdc++

# Libraries
LIBS     := -lkernel32 -luser32 -lgdi32 -lshell32 -lcomctl32 -lcomdlg32 -ladvapi32
# Linker flags
LDFLAGS  := -municode -Wl,--subsystem,windows:$(SUBSYSTEM)

# Strip the release .exe: -s in CFLAGS only reaches the compile steps.
ifeq ($(BUILDTYPE), Release)
LDFLAGS  += -s
endif

# Pin the default goal: the dependency -includes below would otherwise
# make the first .d rule the default target.
.DEFAULT_GOAL := all

# Include generated dependency files
-include $(OBJ_CPP:.o=.d)

# Build Commands #
all: $(NAME)

$(NAME): $(TARGET)

# The .exe
$(TARGET): $(OBJ_CPP) $(OBJ_ASM) $(OBJ_RC)
	$(LD) $(LDFLAGS) -static $(OBJ_CPP) $(OBJ_ASM) $(OBJ_RC) $(LIBS) -o $(TARGET)

# Compilation Rules #
# Compile C++ sources
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cc | $(OBJ_DIR)/asm
	$(CXX) $(CXXFLAGS) -static -c $< -o $@

# Assemble the instruction test routines. -q: say nothing unless it fails.
$(OBJ_DIR)/asm/%.o: $(ASM_DIR)/%.asm $(ASM_DIR)/simd.inc | $(OBJ_DIR)/asm
	$(ASM) -q $(ASMFLAGS) -I$(ASM_DIR) -Fo$@ $<

# Compile .rc -> .res. windres doesn't track what the .rc pulls in, so list it.
$(OBJ_DIR)/%.res: $(SRC_DIR)/%.rc $(HEADERS) $(SRC_DIR)/res/simdtest.ico $(SRC_DIR)/res/simdtest.manifest | $(OBJ_DIR)/asm
	$(RC) $(DEFINES) -I$(SRC_DIR) $< -O coff $@

# The output directories (order-only prerequisites above: made once, and their
# timestamps don't trigger rebuilds). obj/asm/ is the deepest, so -p makes them
# all, the .exe's included.
$(OBJ_DIR)/asm:
	mkdir -p $@

# Cleaning Rules #
# Every architecture and build type at once
clean:
	rm -rf -v $(OUT_ROOT)

# Testing rules #
test:
	ls -la $(TARGET)

# PHONY targets for build deps tracking
.PHONY: all $(NAME) clean test

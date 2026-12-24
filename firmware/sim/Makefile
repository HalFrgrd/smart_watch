# Fast Native Linux/macOS SDL2 UI Simulator for SmartWatch rev13 (~0.2 s rebuild)
# Compiles the exact `app/src/ui/*.c` and `app/src/watch_apps/*.c` files unmodified!

CC      ?= cc
TARGET  := watch_sim
APP_SRC := ../app/src

SDL_CFLAGS := $(shell pkg-config --cflags sdl2)
SDL_LIBS   := $(shell pkg-config --libs sdl2)

GIT_HASH   := $(shell git rev-parse --short=6 HEAD 2>/dev/null || echo nogit0)
GIT_DIRTY  := $(shell git status --porcelain --untracked-files=no 2>/dev/null)
ifneq ($(GIT_DIRTY),)
GIT_HASH   := $(GIT_HASH)*
endif
BUILD_TIME := $(shell date '+%Y-%m-%d %H:%M')

CFLAGS := -O2 -g -std=c17 -Wall -Wextra \
          -DSW_GIT_HASH='"$(GIT_HASH)"' \
          -DSW_BUILD_TIME='"$(BUILD_TIME)"' \
          -I./shims -I$(APP_SRC) $(SDL_CFLAGS)
LDFLAGS := $(SDL_LIBS) -lm

SRCS := \
	sim_main.c \
	sim_fb.c \
	sim_audio.c \
	sim_mocks.c \
	$(APP_SRC)/managers/sports_mgr.c \
	$(wildcard $(APP_SRC)/ui/*.c) \
	$(wildcard $(APP_SRC)/watch_apps/*.c)

.PHONY: all run snap clean

all: $(TARGET)

$(TARGET): $(SRCS) sim_internal.h
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS)

run: $(TARGET)
	./$(TARGET)

snap: $(TARGET)
	./$(TARGET) --snap out

clean:
	rm -rf $(TARGET) $(TARGET).dSYM out snapshot.bmp

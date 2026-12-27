#!/bin/sh
# Builds the LLM5 host simulator (real app.cpp + display.cpp + fonts, stub hardware).
set -e
cd "$(dirname "$0")/.."

SDL_PREFIX="$(brew --prefix sdl2-compat 2>/dev/null || brew --prefix sdl2 2>/dev/null || echo /opt/homebrew/opt/sdl2-compat)"
SDK="$(xcrun --show-sdk-path)"

# This Mac's Command Line Tools clang cannot find the C++ standard headers on
# its own, so point it at the libc++ headers inside the SDK.
clang++ -std=c++17 -O2 -Wall -Wno-unused-function -Wno-unused-variable \
  -nostdinc++ -isystem "$SDK/usr/include/c++/v1" \
  -I sim/stubs -I src -I "$SDL_PREFIX/include/SDL2" \
  src/ui/display.cpp src/ui/fonts_data.cpp src/app.cpp sim/sim.cpp \
  -L"$SDL_PREFIX/lib" -Wl,-rpath,"$SDL_PREFIX/lib" -lSDL2 -lz \
  -o sim/llm5-sim

echo "built sim/llm5-sim"

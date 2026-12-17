#!/bin/bash
# Build xopsHD.exe with llvm-mingw (i686).
# Put the llvm-mingw bin directory on PATH, or pass it in TC:
#   TC=/path/to/llvm-mingw/bin ./build.sh
set -e
if [ -n "$TC" ]; then export PATH="$TC:$PATH"; fi
cd "$(dirname "$0")/src"
mkdir -p ../obj
CXX=i686-w64-mingw32-clang++
FLAGS="$EXTRAFLAGS -O2 -std=gnu++11 -DWIN32 -D_WINDOWS -DNDEBUG -D_CRT_SECURE_NO_WARNINGS -fno-strict-aliasing -Wno-write-strings -Wno-invalid-source-encoding -Wno-unused-value -Wno-deprecated-declarations -Wno-switch -Wno-dangling-else -Wno-parentheses"
OBJS=""
for f in ai collision d3dgraphics-debugfont config d3dgraphics-directx d3dgraphics-opengl datafile debug event gamemain gui-object input main object objectmanager parameter resource scene sound-directsound sound-ezds soundmanager statemachine window netplay netgame; do
  if [ ! -f ../obj/$f.o ] || [ $f.cpp -nt ../obj/$f.o ] || [ -n "$(find . -name '*.h' -newer ../obj/$f.o)" ] || [ -n "$(find . -name '*.inc' -newer ../obj/$f.o)" ]; then
    echo "CC $f"; $CXX $FLAGS -c $f.cpp -o ../obj/$f.o &
  fi
  OBJS="$OBJS ../obj/$f.o"
done
wait
i686-w64-mingw32-windres resource.rc -O coff -o ../obj/res.o
$CXX -mwindows -static -o ../xopsHD.exe $OBJS ../obj/res.o -ld3dx9_43 -ld3d9 -lwinmm -lshlwapi -lgdi32 -luser32 -ladvapi32 -lcomctl32 -ldinput8 -ldxguid -ldsound -lopengl32 -lglu32
echo "BUILD OK: xopsHD.exe"

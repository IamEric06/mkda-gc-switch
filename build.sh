#!/bin/bash
# Builds mkda-gc.nro with devkitPro and lays out the SD card folder. Run setup.sh first.
cd "$(dirname "$0")" || exit 1
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
A="$DEVKITPRO/devkitA64/bin/aarch64-none-elf"; T="$DEVKITPRO/tools/bin"; PC="$DEVKITPRO/portlibs/switch/bin/aarch64-none-elf-pkg-config"
exec > >(tee build-log.txt) 2>&1
fail() { echo; echo "BUILD FAILED. The details are in build-log.txt."; exit 1; }
[ -f work/stage1-path.txt ] && [ -f work/stage2/ftab.c ] && [ -f work/table.c ] || { echo "Run setup.sh first (see README.md)."; exit 1; }
[ -x "$A-gcc" ] || { echo "devkitPro is missing (see README.md)."; exit 1; }
[ -x "$PC" ] && [ -f "$DEVKITPRO/portlibs/switch/lib/libSDL2.a" ] && [ -f "$DEVKITPRO/portlibs/switch/lib/libEGL.a" ] || { echo "Two packages are missing. Run:"; echo "  sudo dkp-pacman -S switch-dev switch-sdl2 switch-mesa"; exit 1; }
export CC="$A-gcc" GEN="$(cat work/stage1-path.txt)"; DRS=external/DolRecomp/src
export F="-w -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -ffunction-sections -fdata-sections -fno-strict-aliasing -fwrapv -ffp-contract=off -fno-math-errno -D__SWITCH__ -D_GNU_SOURCE -Isrc -Iwork/stage2 -I$GEN -I$DRS -I$DEVKITPRO/libnx/include"
mkdir -p build/stage1 build/stage2 build/port
JOBS=$(sysctl -n hw.ncpu 2>/dev/null || nproc)
echo "Compiling the game code, first stage, with $JOBS jobs. This takes a while the first time..."
find "$GEN" -name '*.c' -print0 | xargs -0 -P "$JOBS" -n 1 sh -c '
 o="build/stage1/$(basename "$1" .c).o"
 [ -f "$o" ] && [ "$o" -nt src/fast.h ] || { "$CC" -O2 $F -include src/fast.h -c "$1" -o "$o.tmp" && mv "$o.tmp" "$o"; }' _ || fail
echo "Compiling the game code, second stage..."
find work/stage2 -name '*.c' -print0 | xargs -0 -P "$JOBS" -n 1 sh -c '
 o="build/stage2/$(basename "$1" .c).o"
 [ "$o" -nt "$1" ] && [ "$o" -nt src/fast2.h ] || { "$CC" -O2 $F -c "$1" -o "$o.tmp" && mv "$o.tmp" "$o"; }' _ || fail
echo "Compiling the port itself..."
D="-DUSE_SDL $("$PC" --cflags sdl2)"
"$CC" -O2 $F -c "$DRS/cpu/cpu.c" -o build/port/cpu.o || fail
"$CC" -O2 $F -c work/table.c -o build/port/table.o || fail
"$CC" -O3 $F -c src/native.c -o build/port/native.o || fail
"$CC" -O2 $F -c src/snd.c -o build/port/snd.o || fail
"$CC" -O3 $F $D -c src/gx.c -o build/port/gx.o || fail
"$CC" -O2 $F $D -DSTAGE2 -c src/rt.c -o build/port/rt.o || fail
echo "Linking..."
"$A-g++" -specs="$DEVKITPRO/libnx/switch.specs" -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -Wl,--gc-sections build/stage1/*.o build/stage2/*.o build/port/*.o $("$PC" --static --libs sdl2 egl) -L"$DEVKITPRO/libnx/lib" -lnx -lm -o build/mkda-gc.elf || fail
"$T/nacptool" --create "Mortal Kombat: Deadly Alliance (GameCube recomp)" "Unofficial fan project" "0.4" build/mkda-gc.nacp || fail
O=sdcard/switch/mkda-gc; mkdir -p "$O/game" "$O/save"
ICON="$DEVKITPRO/libnx/default_icon.jpg"; [ -f work/icon.jpg ] && ICON=work/icon.jpg; [ -f icon.jpg ] && ICON=icon.jpg  # your own icon.jpg wins
"$T/elf2nro" build/mkda-gc.elf "$O/mkda-gc.nro" --icon="$ICON" --nacp=build/mkda-gc.nacp || fail
G="$(cat work/game-path.txt 2>/dev/null)"
if [ -f "$G/sys/main.dol" ] && [ ! -f "$O/game/.complete" ]; then
  echo "Adding your game files to the SD card folder..."
  { cp -Rc "$G/files" "$G/sys" "$O/game/" 2>/dev/null || cp -R "$G/files" "$G/sys" "$O/game/"; } && touch "$O/game/.complete" || fail
fi
echo; echo "BUILD OK. Copy the \"switch\" folder from sdcard/ to your SD card."
echo "Do not share the .nro or anything in work/, build/ or sdcard/: they contain the game."

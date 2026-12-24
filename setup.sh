#!/bin/bash
# Translates the game program from your own copy of the disc. Everything it makes stays in work/ on this computer.
# usage: bash setup.sh /path/to/extracted/disc     (the folder that contains "files" and "sys")
set -e
GAME="${1%/}"
[ -n "$GAME" ] && [ -f "$GAME/sys/main.dol" ] || { echo "usage: bash setup.sh /path/to/extracted/disc"; echo "The folder must contain \"files\" and \"sys\"."; exit 1; }
GAME="$(cd "$GAME" && pwd)"; cd "$(dirname "$0")"
for t in git cmake python3 cc; do command -v $t >/dev/null || { echo "Missing program: $t (see README.md)"; exit 1; }; done
sha() { python3 -c 'import hashlib,sys;print(hashlib.sha1(open(sys.argv[1],"rb").read()).hexdigest())' "$1"; }
[ "$(sha "$GAME/sys/main.dol")" = "4f18ff7db811b3c8e74e3dda20359aebd1d469ec" ] || { echo "This is a different version of the game. Only the European disc GMKP5D (revision 0) is supported."; exit 1; }
ELF="$GAME/files/mk5gc_release.elf"; [ -f "$ELF" ] || { echo "files/mk5gc_release.elf is missing from the extracted disc."; exit 1; }
if ! python3 -c "import PIL" 2>/dev/null; then echo "Installing Pillow (for the icon)..."; python3 -m pip install --user --quiet pillow || python3 -m pip install --user --quiet --break-system-packages pillow || { echo "Could not install Pillow: run  python3 -m pip install --user pillow"; exit 1; }; fi
REV=02e27aca1c408cfcb2a4079a3a5b5ab3ae39d340
if [ ! -d external/DolRecomp ]; then echo "Downloading DolRecomp..."; git clone --quiet https://github.com/ExpansionPak/DolRecomp external/DolRecomp; fi
git -C external/DolRecomp checkout --quiet $REV; git -C external/DolRecomp submodule --quiet update --init --recursive
echo "Building DolRecomp..."; mkdir -p work
python3 tools/banner2icon.py "$GAME/files/opening.bnr" work/icon.jpg 2>/dev/null || echo "Note: no icon was made from the disc banner; the default icon will be used."
cmake -S external/DolRecomp -B external/build -DCMAKE_BUILD_TYPE=Release > work/setup-log.txt 2>&1 && cmake --build external/build --config Release >> work/setup-log.txt 2>&1 || { echo "DolRecomp did not build; see work/setup-log.txt"; exit 1; }
DR=$(find external/build -name dolrecomp -type f | head -1)
python3 tools/makemap.py "$ELF" work/game.map
echo "Translating the game, first stage..."
"$DR" --map work/game.map "$GAME/sys/main.dol" GMKP5D work/stage1 >> work/setup-log.txt 2>&1 || { echo "Translation failed; see work/setup-log.txt"; exit 1; }
GEN=$(dirname "$(find work/stage1 -name generated.h | head -1)")
echo "Translating the game, second stage (takes a few minutes)..."
python3 tools/translate.py "$GEN" "$GAME/sys/main.dol" work/game.map src/native.c work/stage2
{ echo '#include "generated.h"'; echo 'typedef void(*Fn)(CPUState*);Fn chunk_table[]={'; for f in "$GEN"/chunks/*.c; do b=$(basename "$f" .c); echo "func_${b##*_},"; done; echo '};const unsigned chunk_count=sizeof chunk_table/sizeof*chunk_table;'; } > work/table.c
echo "$GEN" > work/stage1-path.txt; echo "$GAME" > work/game-path.txt
echo; echo "SETUP OK. Now run: bash build.sh"

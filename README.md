# Mortal Kombat: Deadly Alliance (GameCube recomp)

An unofficial, fan-made way to run the **GameCube version** of *Mortal Kombat: Deadly Alliance* on a Nintendo Switch with homebrew. It is a static recompilation: the game's program is translated to C on your own computer and combined with a new runtime for the console's hardware. It is not an emulator with a ROM inside.

> **No game files are included, and you can't play with this repository alone.** You need your own copy of the European GameCube disc. Please don't ask for game files or a finished `.nro`, and don't post them in issues.

## Status

Tested on an original Switch with Atmosphère, where menus, videos and fights run smoothly. Sound, music and saving to a virtual memory card work.

- Only the **European version, disc ID `GMKP5D`, revision 0** is supported. The setup script checks this.
- One or two players. See [Controls](#controls) for the supported controllers.
- Two routines that were tuned by hand in the original test build are not in this repository, so videos and fights need somewhat more processor time here.

## What you need

- A Switch that can run homebrew, started with **title takeover** (hold R while opening an installed game). Applet mode doesn't have enough memory.
- Your own GameCube disc, extracted to a folder. In [Dolphin](https://dolphin-emu.org): right-click the game → *Properties* → *Filesystem* → right-click *Disc* → *Extract Entire Disc*. You get a folder with `files` and `sys` in it.
- A Mac or Linux computer with `git`, `cmake`, `python3` and a C compiler. On a Mac: `xcode-select --install` and `brew install cmake`.
- [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the Switch packages:

  ```
  sudo dkp-pacman -S switch-dev switch-sdl2 switch-mesa
  ```

## Building

```
bash setup.sh /path/to/extracted/disc
bash build.sh
```

/path/to/extracted/disc is a placeholder for your folder that contains the game files dumped from your disc (example: /Downloads/MKDA-EU). `setup.sh` downloads [DolRecomp](https://github.com/ExpansionPak/DolRecomp), then translates the game program from your disc. `build.sh` compiles everything and puts your game files next to the result.

Then copy the `switch` folder from `sdcard/` to your SD card. It should end up like this:

```
/switch/mkda-gc/mkda-gc.nro
/switch/mkda-gc/game/files/...
/switch/mkda-gc/game/sys/...
/switch/mkda-gc/save/
```

The icon is made automatically from the logo already on your disc (`files/opening.bnr`), so the `.nro` shows the game's logo in the Homebrew Menu. Want a different icon? Put a 256×256 `icon.jpg` next to `build.sh` before building and it is used instead.

## Controls

| Switch | GameCube |
|---|---|
| D-pad or left stick | D-pad |
| Right stick | C-stick |
| A / B / X / Y | A / B / X / Y |
| ZL or L | L |
| ZR | R |
| R | Z |
| + | Start |

Joy-Con pairs, Pro Controllers and handheld mode all use this layout. A single Joy-Con on its own is not supported.

**Two players:** controller 1 is player 1 and controller 2 is player 2. In handheld mode with one extra controller, whoever presses a button first is player 1. To join, player 2 presses **+** on the character screen.

## Options

Put these files into `/switch/mkda-gc/` on the SD card:

- `no-boost.txt` (empty): leaves the processor at its normal speed. Otherwise the port sets it to 1785 MHz while the game runs, which is the console's own fast setting, and puts it back when you quit. The faster setting uses more battery.
- `scale.txt` containing `2` or `3`: draws the picture at two or three times the original resolution. This needs more graphics power.

If something goes wrong, `log.txt` and `crash.txt` in the same folder help to find the reason.

## How it works

| File | What it does |
|---|---|
| `tools/makemap.py` | reads the function names from a file on your disc |
| `tools/translate.py` | second translation stage: rewrites DolRecomp's output so that the game's registers live in C variables |
| `src/rt.c` | runtime: interrupts, timers, disc, memory card, controller, main loop |
| `src/gx.c`, `src/gxgl.h` | graphics chip: reads the command stream and draws with OpenGL |
| `src/snd.c` | sound chip: runs the game's audio command lists |
| `src/fast.h`, `src/fast2.h` | quick memory and floating point helpers for the translated code |
| `src/native.c` | plain C versions of a few general routines |

## Contributing

Please never commit anything that was made from the game: disc files, the contents of `work/`, `build/` and `sdcard/`, `.nro` or `.elf` files, or pictures and sounds from the game. The `.gitignore` leaves them out; please keep it that way.

## Legal

This project is not affiliated with, endorsed by or connected to Midway, Warner Bros. Games, NetherRealm Studios or Nintendo. *Mortal Kombat* and all related names belong to their owners and are used here only to say which game this works with.

The code in this repository is released under the [GNU General Public License v3](LICENSE).

## Credits

- [DolRecomp](https://github.com/ExpansionPak/DolRecomp) (GPLv3) does the first translation stage and provides the processor model.
- [devkitPro](https://devkitpro.org), libnx, SDL2 and Mesa make Switch homebrew possible.
- The code was written with Claude, Anthropic's AI model, and tested on real hardware by the project's owner.

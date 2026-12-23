# Samurai: Way of the Warrior for S60 3rd Edition

A native port of the iPhone game *Samurai: Way of the Warrior* (2009, Unity iPhone 1.x) to Symbian S60 3rd Edition FP2 phones with a 320 x 240 landscape screen (made for the Nokia E72; it also runs on the E63 / E71 without a float unit), with a separate build for the Nokia E6 (Symbian^3, 640 x 480). Version 1.0.

The game is not emulated. Its C# scripts were translated by hand to C++, and a small runtime does the part of Unity the game needs. The repository holds **code only**: you need your own copy of the game (the `.ipa`), whose data is converted on your computer.

## How it works

| Part | Where | What |
|---|---|---|
| Data tools | `tools/` | Read the Unity 1.x serialized files (`uasset.py`, `scene.py`, `mono.py`), decode the PVRTC textures (`c/pvrtc`, `textures.py`) and pack every scene into a `.pak` file the runtime maps directly (`pack.py`). `genfields.py` writes the C++ field loaders of the game's scripts from the C# class layouts. |
| Runtime | `src/` | A minimal Unity: game objects, transforms, components, the script life cycle (Awake, Start, FixedUpdate at 50 Hz, Update, coroutines, Invoke, SendMessage), skinned animation with layers, fades and mixing transforms, box-collider raycasts and triggers, a mono 22050 Hz sound mixer, player prefs, and a software renderer (RGB565, 1/z buffer, 8-bit textures). |
| Game | `src/game/` | The game's scripts in C++, with the original class and member names: player, the four enemy AIs, animation states, combos and counter-attacks, zones, dojo rounds, HUD, menus and comics. |
| PC host | `pc/plat_pc.cpp` | Headless test runner: plays a key script and writes frames as `.ppm`. |
| Phone | `symbian/` | The S60 shell: direct screen access, a high-resolution frame timer, PCM stream for the effects, and MP3 music through the phone's player. It also has a small C library (`slibc.cpp`), so Open C is not needed. |

## Building

1. Put the game's `.ipa` in this folder and unpack it into `orig/` (`orig/Payload/Samurai.app/Data` must exist).
2. Build the texture decoder: `gcc -O2 -o tools/c/pvrtc tools/c/pvrtc.c`.
3. Pack the data: `python3 tools/pack.py`, then `python3 tools/textures.py` and `python3 tools/launcher_art.py`. You need numpy and Pillow. This writes `data/*.pak`, the music as `.mp3`, and the launcher backgrounds `data/ui0.bin` and `data/ui1.bin`.
4. PC test: `g++ -O2 -o pc/run src/*.cpp src/game/*.cpp pc/plat_pc.cpp`, then for example `./pc/run 900 -shot 60 -keys "60:F 62: 100:F 102:"`. Frames go to `pc/out/`.
5. Icon: the application icon is made from the game's own artwork, so it is not in the repository. Put a 24-bit `symbian/data/icon.bmp` and an 8-bit `symbian/data/icon_mask.bmp` (same size, for example 64 x 64, white = visible) there, for instance made from `orig/iTunesArtwork`.
6. Phone: install a GnuPoc / S60 3rd FP2 SDK with GCCE. Put `SYMBIAN_ENV` (a script that sets `EPOCROOT` and `PATH`) and `SIGNKEY` (path of your `.cer`/`.key` without the extension) in `local.env`, then run `./build_symbian.sh`. It writes `dist/Samurai_S60v3.sisx`, which holds the game data. Install it only on your own phone. The same file runs on phones with a VFP float unit (E72) and without one (E63, E71): the engine is compiled twice into it (`symbian/src/eng/`, namespaces `eng_vfp` and `eng_soft`) and the launcher picks the copy the phone can run.
   `./build_symbian.sh e6` (or `all`) builds `dist/Samurai_E6_640x480.sisx` for the Nokia E6 (Symbian^3, 640x480, touch, no soft keys; macro `E6`, everything in `#ifdef E6`). The game still draws 320x240; the graphics chip (`libgles_cm.dll`, `symbian/src/e6gl.h`) enlarges it to the whole screen, or else the window server, or else direct screen access: the first that needs at most 25 ms per picture is kept (`launcher.cfg`). Keys there: P = game menu, Backspace = combo list. Both files have the same UID.

## Launcher

The phone app opens on a launcher with these entries:
- **PLAY**
- **3D Resolution**, from 320x240 down to 160x120. The 3D picture is drawn smaller and stretched to the screen; the HUD, menus and comics stay sharp.
- **Frame Skip**: AUTO leaves a picture out when a step ran late; 1 and 2 always leave pictures out.
- **FPS HUD**: frames shown per second, and milliseconds per game step.
- **Key Settings**: every action can be given another key.

The choices are kept in `launcher.cfg` in the data folder.

## Controls (E72, default keys)

| Key | Action |
|---|---|
| D-pad | Walk |
| 4 / F | Slash right to left |
| 5 / G / centre key | Slash forward |
| 6 / H | Slash left to right |
| Left soft key | Game menu (Resume / Exit game) |
| Right soft key | Combo list |
| * or # | FPS HUD on / off |
| Red key | Leave |

Combos follow the original swipe directions: 4 stands for ←, 6 for →, and 5 for ↑. Pressing a slash while an enemy winds up its blow sets up a counter-attack, as touching did on the iPhone. In the comics, right / 5 goes to the next page, left to the previous page, and up / down scroll.

The phone writes `log.txt` (fps, memory, errors) next to the data in `\data\samurai\`.

## Licence

The code is under the GNU General Public License v3 (`LICENSE`). The game itself, its data, art and music belong to their owners and are not part of this repository.

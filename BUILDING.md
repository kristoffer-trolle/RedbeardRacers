# Building Redbeard Racers

You need your own copy of LEGO Racers (PC, 1999). The voices, footsteps, our own songs and the loading pictures are not in this
repository, so the game is quieter without them.

## PC (Windows)

Needs GCC (MinGW-w64), CMake, Ninja and Python 3.12. Unpack the SDL2 2.30.9 MinGW development package
into `third_party/SDL2-2.30.9`.

```sh
cmake -S . -B build -G Ninja
cmake --build build -j 2

python -I tools/ripper/rip.py "LEGO Racers.iso" --out gamedata/out
python -I tools/head/make_head.py gamedata/out
python -I tools/lang_font.py --fetch
python -I tools/lang_font.py gamedata/out/pc
python -I tools/sfx_fuse.py          # the TNT fuse sound (made, not ripped)
python -I tools/sfx_weather.py       # the rain and the thunder (made, not ripped)
python -I tools/sfx_noob.py          # the noob's growl (made, not ripped)

BRW_DATA=gamedata/out/pc ./build/brw.exe
```

## Wii and 3DS

Needs devkitPro (`wii-dev` / `3ds-dev`).

```sh
make -f Makefile.wii -j2      # build-wii/brw.dol
make -f Makefile.3ds -j2      # build-3ds/brw.3dsx
make -f Makefile.3ds N3DS=1 -j2   # build-n3ds/brw_new3ds.3dsx: the New 3DS only - stereoscopic 3D, sees further, more people and cars
```

The data (after the PC steps above; the 3DS data is made from both the PC and the Wii data):

```sh
python -I tools/ripper/rip.py "LEGO Racers.iso" --out gamedata/out --target wii
python -I tools/head/make_head.py gamedata/out
python -I tools/lang_font.py gamedata/out/pc gamedata/out/wii
python -I tools/sfx_fuse.py          # (again: now for the Wii data too)
python -I tools/sfx_weather.py       # (the same)
python -I tools/sfx_noob.py          # (the same)
mkdir -p build-test && gcc -O2 -o build-test/bra_adpcm.exe tools/bra_adpcm.c
python -I tools/used_files.py build/brw.exe gamedata/out/pc
python -I tools/make_pack.py --used gamedata/out/used_files.txt gamedata/out/wii gamedata/out/pc
python -I tools/make_3ds.py --used gamedata/out/used_files.txt
```

`make_pack.py` turns the PC folder's songs, radio and voices into Ogg Vorbis (`tools/pc_vorbis.py`, "BRA3", decoded by
`src/vendor/stb_vorbis.c` on the PC only) when ffmpeg with libvorbis is on the PATH; without it they stay ADPCM (BRA2), which the
game reads as well. The Wii and the 3DS always use ADPCM, and `make_3ds.py` turns the textures into the 3DS GPU's own 16-bit format.

The data ends up in three packs per system: `own.bin` (our voices, sounds, texts, loading pictures), `music.bin` (our songs and radio)
and `pack.bin` (everything made from the disc: never in a release or an update). The PC's three are in `gamedata/out/pcrel/`;
`gamedata/out/pc` is the loose folder for working on the game.

### Releases and updates

The version is in `src/core/version.h`: count `BRW_VER_MINOR` (or `MAJOR`) up for every release, and `BRW_DISC` when the game needs new
files from the disc (the games out there then say that the data must be made again on a PC, instead of updating).
Build everything (`build/` without `BRW_DEV`, Wii, 3DS, New 3DS, Android), run `make_pack.py` + `make_3ds.py`, then

```sh
python -I tools/make_release.py       # dist/<version>/: the Windows zip, the APK, the single files and the signed update.txt
python -I tools/publish_release.py    # GitHub: the release, then update.txt in the repository's root; older releases are deleted (both with `--pc` or `--android`: only that system, the older stay)
```

`Redbeard Racers.exe` (`win/launcher.c`) runs `tools/setup.py` on the first start: it makes `pack.bin` from the player's own disc in
`disc/` and puts the ready made `own.bin` + `music.bin` (`setup/own/`) beside it, for the PC, the Wii and the 3DS (`sdcard/`).

The game's update (`src/net/update.c`, the first thing at every start) reads `update.txt` from the main branch: a version, and per
system the files with size, SHA-256 and pack id. The list must carry our signature (ECDSA P-256, public key in `src/net/update_key.h`);
the private key is not in the repository, so a fork needs its own pair and its own address (`LIST_URL`). Only what changed is fetched,
to `<file>.new`, checked, and put in place. TLS: a part of BearSSL (`src/vendor/bearssl`). Test: `BRW_UPDATE_URL=<list>`, `BRW_NOUPDATE=1`.

SD card, Wii: `apps/brw/boot.dol` (= `brw.dol`), `wii/meta.xml`, `wii/icon.png` and `apps/brw/data/` (= `own.bin`, `music.bin`, `pack.bin` and `loading*.img` of `gamedata/out/wii`).
SD card, 3DS: `3ds/brw/brw.3dsx` and `3ds/brw/data/` (= `gamedata/out/3ds`). The New 3DS version: `3ds/brw_new3ds.3dsx`, with the
same `3ds/brw/data/`.

## Android TV

A separate build for Android TV / Google TV boxes (Android 8.0 or newer, a pad such as a wired Xbox 360 controller in the USB
port; the remote works in the menus). It is a NativeActivity (no Java code, no Gradle): OpenGL ES 2.0 (`src/render/render_gles.c`),
AAudio, the pad through Android's input queue (`src/platform/platform_android.c`). Needs the Android SDK with `build-tools`,
`platforms;android-35`, `ndk` and `cmake`, and a JDK (17).

```sh
python -I tools/make_android.py                    # build-android/RedbeardRacers.apk (armeabi-v7a + arm64-v8a)
python -I tools/make_android.py --install --data --run --serial <box-ip>:5555
```

The APK holds our own data (`assets/own/`: songs, radio, voices, sound effects, loading pictures, languages - the PC data after
the PC steps and `make_pack.py` above, Ogg Vorbis) and `used_files.txt`. The game makes the rest itself: without data it shows a
screen that asks for READ_EXTERNAL_STORAGE and looks on every volume for a folder `RedbeardRacers` with `data1.cab` + `data1.hdr`
(or an `.iso`) from the disc; OK opens a folder browser (Google TV has no folder picker of its own). Then
`src/rip/rip.c` (the ripper in C, the same output as `tools/ripper/rip.py --target pc` + `tools/head/make_head.py`) rips the disc,
its sounds are made ADPCM, and the ripped data + our own data are packed into `pack.bin` (`src/platform/android_import.c`). All of
it is in `Android/data/com.redbeardracers.game/files/game/`. A new APK with other own data packs again without the stick; a new
ripper (`RIP_VERSION`) asks for the disc files again. Check the C ripper against the Python one on the PC:
`cmake --build build --target brw_rip`, then `build/brw_rip.exe "temp/LEGO Racers.iso" temp/ripc` and compare with
`rip.py --target pc` (byte for byte, `.txt` without CR).
`--data` copies a finished data folder (`pack.bin`, `load/`, `music/`, `radio/`) with adb instead (marked `own.txt` = dev: the
game leaves it alone). `--stick F:` puts the APK and `RedbeardRacers/data1.cab` + `data1.hdr` (from `--disc`, default
`temp/LEGO Racers.iso`) on a USB stick, as a player would. The APK is signed with a key made on the first build
(`local/android/release.keystore`): keep it, an update must be signed with the same key.
Pad: Start = pause, Back = help, the rest as the Xbox controller on the PC. Buttons are read by Linux scancode first
(`pad_scan`), so a pad whose key codes Android maps oddly still works. Debugging: `adb logcat -s brw` shows every key press.
On the box: Settings > Device Preferences > About > click "Build" seven times, then Developer options > USB debugging / network
debugging on, and `adb connect <box-ip>:5555`. An `env.txt` (KEY=VALUE lines) in the files folder sets the test hooks.

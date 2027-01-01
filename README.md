# Redbeard Racers

**A free open-world LEGO pirate fan game, based on LEGO Racers (1999).**

<p align="center">
  <a href="https://youtu.be/bd2od6TTY2A"><img src="https://gist.githubusercontent.com/kristoffer-trolle/d071328c0e3dc8797d5b7af7edbc05ea/raw/e7fe83139e7894cced26277f24d1ae90ae2f8d95/trailer.gif" width="640" alt="Watch the Redbeard Racers trailer on YouTube"></a>
  <br>
  <a href="https://youtu.be/bd2od6TTY2A"><b>▶ Watch the trailer</b></a>
</p>

Think GTA, but with toy bricks and pirates. You are LEGO's Captain Redbeard, loose on a big open island where nearly everything can be
driven, flown, thrown or blown up. It is a pure sandbox built on the bricks, cars and characters of the 1999 PC classic LEGO Racers.
There is no right way to play, you don't need to be able to read, and kids will love it. Made by a dad and his son.

- 🏎️ Drive every car you see, or build your own, brick by brick
- 🐉 Fly a dragon, a helicopter or a spaceship to the Ice Planet
- ⚔️ Take on knights, bandits and giant bosses with silly cartoon weapons
- ⛏️ Dig for gold in the mine, and explore the temple under the pyramid
- 🎧 Be the DJ at the volcano club, win the race, or build a giant gold statue of yourself

Everything on screen has icons, and the game is in English, Danish and Chinese.

## A few nerdy details

- Runs on **PC, Wii, Nintendo 3DS and Android TV**, from the same code
- Its own small engine, written from scratch in C, with no Unity or Unreal
- One big island with day and night and no loading screens between places
- Aims for 60 frames a second, even on a 3DS
- Plays with keyboard, Xbox controller, Wii Remote, GameCube controller, the 3DS buttons or the TV remote (menus)

## How to play

You need **your own copy of LEGO Racers** (PC, 1999). It is not included, and we can't give it to you.
Click your system below to see how to install it.

<details>
<summary><b>Windows PC</b></summary>

1. Download `RedbeardRacers-...-windows.zip` from [Releases](../../releases) and unzip it.
2. Copy **one** of these into the `disc` folder, next to `Redbeard Racers.exe`:
   - your disc image: `LEGO Racers.iso`
   - or, from the CD itself: the two files `data1.cab` and `data1.hdr`
3. Start `Redbeard Racers.exe`. The first time, it spends a couple of minutes getting the data ready. Then have fun!

</details>

<details>
<summary><b>Wii or 3DS</b></summary>

The consoles can't read the CD files directly, so the PC converts them for you. Your console must be able to run homebrew.

1. Do the Windows PC steps first.
2. Open the new `sdcard` folder. Copy **everything** inside `sdcard/wii` (for Wii) or `sdcard/3ds` (for 3DS) to your SD card.
3. Put the card in your console and start Redbeard Racers from the Homebrew menu. (New Nintendo 3DS: pick the "New 3DS" one, it is in 3D.)

</details>

<details>
<summary><b>Android TV box</b></summary>

Works on Android TV and Google TV boxes (Android 8 or newer). Play it with a **wired Xbox 360 controller** in the box's USB port.
The remote only works in the menus. Some unofficial Xbox 360 controllers are not seen as a controller by Android, and their
buttons then act as remote buttons. No PC program is needed: the game makes its data itself from your disc files.

1. Make a folder called `RedbeardRacers` on a USB stick.
2. Open your `LEGO Racers.iso` (double-click it: Windows, macOS and Linux open it like a drive) or put in the CD. Copy the two
   files `data1.cab` and `data1.hdr` into the `RedbeardRacers` folder on the stick.
3. Download `RedbeardRacers.apk` from [Releases](../../releases) and copy it to the stick.
4. Put the stick in the TV box. Install a file manager from the Play Store, such as **X-plore File Manager**.
5. In the file manager, open the stick and click `RedbeardRacers.apk`. Allow it to install apps when Android asks, then install.
6. Start Redbeard Racers and say yes when it asks for access to your files. The first time, it makes the game data from your disc
   files (less than a minute). After that, the stick isn't needed. If it doesn't find the stick, press **OK** and find the folder
   yourself with the remote.

Controller: **A** jump, **Y** use (get in, buy), **B** back (in the car: handbrake), **RT** fire or gas, **LT** run or brake,
**RB** grab and throw, **X** taunt, **d-pad** weapons and power-ups, **Start** pause, **Back** help.

</details>

**New versions come by themselves:** when the game starts and is online, it looks for a newer version and fetches it, on all systems.
Offline, it just starts.

<details>
<summary>Is my LEGO Racers copy the right one?</summary>

This is the version we use. Others may work, but are not tested.

| File | Size | SHA-1 |
|---|---|---|
| Disc image (`.iso`) | 212,035,584 bytes | `ddeb47152f52ad2e66b4c0157380e25223b2602f` |
| `data1.cab` | 97,271,970 bytes | `e0077c341c84e760949689dd9cb1affbb4d259e8` |
| `data1.hdr` | 7,107 bytes | `75f5339b0879c736a9c97b2d553a587df0a48d80` |

</details>

## How to build

For programmers: see [BUILDING.md](BUILDING.md).

---

A free fan project. LEGO® is a trademark of the LEGO Group, which does not sponsor, authorize or endorse this project.

<div align="center">

# ✈️ Sopwith for the WiFi Pineapple Pager 🍍

**The biplane game of 1984. Bomb their buildings, shoot down their planes, mind the ox.** 🐂

<img src="img/hero.gif" width="720" alt="Sopwith on a WiFi Pineapple Pager: the title; the beginner's help, which names the Pager's buttons, and a take-off; bombs on two buildings; an oil tank that goes up and throws its pieces across the sky; a dogfight with the computer's planes, which the player loses; the Pager's menu, and the plane flying itself home; the last building, shot from the air, THE END, and a flight into the sunset">

**[🚀 Get playing](#-get-playing)** ·
**[🎮 Buttons](#-buttons)** ·
**[💡 Tips](#-tips)** ·
**[📟 It uses the Pager](#-it-uses-the-pager)** ·
**[📡 Over Wi-Fi](#-dogfights-over-wi-fi)** ·
**[🧠 How it works](#-how-it-works)** ·
**[🧪 Tests](#-tests)**

[![tests](https://github.com/lmacken/sopwith-pager/actions/workflows/tests.yml/badge.svg)](https://github.com/lmacken/sopwith-pager/actions/workflows/tests.yml)

</div>

[Sopwith](https://en.wikipedia.org/wiki/Sopwith_(video_game)) is the biplane game that
PCs had in the 1980s: four colours, a beeping speaker, and a plane that is hard to keep in
the air. David L. Clark wrote it at BMB Compuscience in 1984, to show what the company's
network could do. This is [SDL Sopwith](https://github.com/fragglet/sdl-sopwith) 2.9.0, the
careful edition of it that Simon Howard and others keep alive, on the Hak5 WiFi Pineapple
Pager, with a new layer underneath that speaks to the Pager's screen, buttons, buzzer, lights
and motor.

**Nothing to buy, nothing else to download.** The game is free software, and all of it is in
one small zip. 📦

## 🎁 What you get

- ✈️ **The whole game**: novice and expert flights, the computer's planes to fight, and games
  over the network. The rules are untouched, and [the tests prove it](#-tests)
- 🌅 **More sky**: the Pager's screen is 480 dots wide and the PC's was 320, so a flight shows
  half as much again of the world, dot for dot. One setting gives the PC's picture back
- 🎮 **Seven buttons are enough**: the D-pad is the stick and the throttle, GREEN the gun, RED
  the bombs
- ⏸️ **Hold Power** and the game stands still: fly home, start over, sound, lights, quit
- 🔊 **The PC speaker**, on a buzzer: the title's tune, the engine, the gun, the whistle of a
  falling bomb
- 💡 **Lights that say how the plane is**, and whether there are bombs and rounds left
- 📳 **It shakes** when you are hit, and longer when you hit the ground
- 📡 **Dogfights over Wi-Fi**, against another Pager or against SDL Sopwith on a PC
- 🏆 **High scores and medals**, with a name written by D-pad
- 🗺️ **More missions**: upstream's other maps are in the zip

## 🎬 In action

| | |
|:---:|:---:|
| ![Two bombs fall on two buildings, and both go up](img/bombs.gif)<br>💣 Bombs away | ![A bomb hits an oil tank, and burning pieces fly across the whole screen](img/tank.gif)<br>🛢️ Never park next to the oil tank |
| ![Two of the computer's planes come for the player's, bullets fly, and the player goes down](img/dogfight.gif)<br>⚔️ The computer's planes shoot back | ![Power is held, the Pager's menu opens with "fly home" in it, and the plane turns round by itself](img/home.gif)<br>🏠 Out of bombs? The menu flies you home |

The last building of a level, and what comes after it: 🌇

<div align="center">
<img src="img/end.gif" width="480" alt="The plane shoots the building on the cliff at the edge of the map; THE END appears, and the plane flies into the sunset, smaller and smaller">
</div>

And two Pagers in one sky, each with its own view: one bombs the other's oil tank. 📡

<div align="center">
<img src="img/net.gif" width="480" alt="Two pictures, one above the other: the same moment of a game over the network as each of the two players sees it. A plane bombs an oil tank, and both screens fill with its pieces">
</div>

These come from the port itself, dot for dot and at the game's own speed, ten pictures a
second; only the film at the top hurries in places. A program was flying, with the same
seven buttons that you have.

## 🚀 Get playing

**You need** a computer with `curl` and `unzip`, and on the Pager firmware 2.1.0 or later.

### 1️⃣ Get it 📥

```bash
curl -LO https://github.com/lmacken/sopwith-pager/releases/latest/download/sopwith-pager.zip
unzip -o sopwith-pager.zip
```

### 2️⃣ Copy it to the Pager 🔌

Connect the Pager by USB, then:

```bash
ssh root@172.16.52.1 mkdir -p /root/payloads/user/games
scp -O -r sopwith root@172.16.52.1:/root/payloads/user/games/
```

The same again updates it later. Your scores and settings stay.

### 3️⃣ Take off 🛫

On the Pager: **Payloads → Games → Sopwith**, press any button, and choose *single player*,
then *novice*.

### 🔨 Or build it yourself

With `git` and [Podman](https://podman.io) or Docker on Linux (or WSL):

```bash
git clone https://github.com/lmacken/sopwith-pager
cd sopwith-pager
tools/package       # into build/package/sopwith/, and a zip
```

☕ The first time, this downloads OpenWrt's compiler: 700 MB. Then copy
`build/package/sopwith` to the Pager as above.

## 🎮 Buttons

![What every button does](img/buttons.svg)

| | Press | To |
|:---:|---|---|
| ⬇️ | D-pad down | pull the nose up, as with a stick |
| ⬆️ | D-pad up | push it down |
| ➡️ | D-pad right | go faster |
| ⬅️ | D-pad left | go slower |
| 🟢 | Green | fire the gun |
| 🔴 | Red | drop a bomb |
| 🔃 | ⚡ Power, tapped | flip the plane over |
| ⏸️ | ⚡ Power, held | the Pager's menu, and the game stands still |

In menus, the D-pad chooses, 🟢 **takes** and 🔴 goes **back**. For a name, up and down change
the letter, right goes on, left takes one back.

Would you rather push up to go up? *Game options → Key bindings* puts anything on any button;
that is the game's own menu.

A USB keyboard has the keys of the PC game, if it is plugged in before the start.

## 💡 Tips

- 🐣 **Start as a novice.** The plane cannot stall, bombs and rounds never run out, and there
  are no birds.
- 🛫 **Full throttle first**: hold right until the plane is fast, then pull up. Too slow, and
  it stalls.
- 💣 **A bomb keeps the plane's speed.** Drop it flying level, well before the building, and
  do not dive after it.
- 🏠 **Out of bombs, rounds or fuel?** Hold Power and take *fly home*. The plane lands
  itself and is mended and loaded. It is not a perfect pilot: ask for it near home, with
  nothing in the way.
- 🔫 **The gun breaks buildings too.** Those on the cliffs at both ends of the map are easier
  shot than bombed.
- 🙃 **After half a loop the plane is on its back.** Tap Power.
- ☁️ **The top of the sky stalls the plane.** Hold the nose up (D-pad down) until it flies
  again.
- 🐦 **Shoot through a flock** and the birds scatter. The computer's planes fly into them
  too. So do you.
- 🤫 **On the train?** The Pager's menu has the sound, in three volumes and off, the
  vibration and the lights.
- 🗺️ **Another mission?** Copy one of the files in `maps` next to the game as `mission.sop`.
- ⏱️ **How fast is it?** Put an empty file called `fpslog` in the game's folder on the
  Pager. After you quit, `fps.log` is next to it.

## 📟 It uses the Pager

| | |
|---|---|
| 🖥️ **The screen** | all 480 columns of it in a flight; the title and the menus as they were drawn, 320 wide, in the middle |
| 🔊 **The buzzer** | is the PC's speaker: every note the game plays, at its pitch. The engine is far too low for it, as it was for that speaker: what you hear is its ticking |
| 🚥 **The D-pad's light** | 🟢 at home, being mended and loaded · 🔵 the plane flies itself home · 🟠 stalled, or blinking: the fuel runs low · 🔴 hit, falling, crashed |
| 💡 **The buttons' lamps** | GREEN's is on while there are rounds, RED's while there are bombs |
| 📳 **The motor** | a tap when the plane is hit, a long buzz when it crashes |
| 🔆 **The backlight** | goes up for the game if it is set low, and back after it: the game is thin lines on black |
| 🔋 **The battery** | is in the Pager's menu |
| 📡 **Wi-Fi** | for a game against somebody else |

## 📡 Dogfights over Wi-Fi

Two players in one sky, each with a base and buildings of their own: bomb the other's, and
keep yours. Both machines have to be on one network: two Pagers on the same Wi-Fi, or a Pager
and a PC with SDL Sopwith 2.9.0 that is connected to it.

1. One chooses *network game → listen for connection*. The screen shows the Pager's address.
2. The other chooses *connect to remote host* and writes that address with the D-pad. The
   beginning of it is there already, and after the first game all of it.

On a PC, `sopwith -j 172.16.52.1` joins a Pager that listens at the other end of its USB
cable, and `sopwith -l` listens for one. When the game is over, or the other player has
gone, the Pager is back at the title.

Nothing stands still for one of two: in such a game the Pager's menu lies over the flight,
and the flight goes on. And with the wide view you see further than a PC does: *Wide view:
off* is the fair fight.

## 🧠 How it works

The Pager is a small machine: a 580 MHz MIPS processor without floating point, a screen
that is mounted sideways behind a slow bus, and a buzzer.

| | |
|---|---|
| 🎮 **The game** | [SDL Sopwith](https://github.com/fragglet/sdl-sopwith), with a few lines added to six of its files and none changed or removed: [`engine/UPSTREAM`](engine/UPSTREAM) lists them. |
| 🧩 **In place of SDL** | Upstream keeps what touches a machine's screen, keys and speaker in one folder, `src/sdl`. [`engine/pager/`](engine/pager) is that folder again, for the Pager. |
| 🖥️ **The screen** | The game draws four colours, a byte for a dot. Its picture is turned a quarter, made into the panel's colours and sent by a second thread, while the game goes on. |
| 🔊 **The speaker** | The game only ever says how fast the speaker is to click. That square wave is made as one, a sample being how much of its time the wave was high, and then filtered for a buzzer as in the [DOOM port](https://github.com/lmacken/doom-pager), where the buzzer was measured. |
| 🎛️ **The buttons** | are keys to the game, with names of their own, which is why its key bindings menu and its beginner's help just work. |

**Is a wider picture still Sopwith?** The game's world is 3000 dots wide, and a PC showed 320
of them at a time. Showing 480 changes nothing in that world: the tests fly the same game at
both widths, and in upstream's own code, and compare every turn. If you want the picture of
1984 as well, the Pager's menu has *Wide view: off*.

## 🧪 Tests

Every push to `main` is tested on GitHub, without a Pager:

- 🧬 **The game's files are upstream's**, but for the lines that were added, and built without
  those lines the game flies exactly the same games.
- 🤖 **A pilot that has the seven buttons and nothing else** wins levels, as a novice and as
  an expert, and flies home by the Pager's menu when the bombs run out.
- 📟 **The program for the Pager**, in an emulator of its processor, flies the same game as
  a PC, picture for picture.
- 🎮 **Every button** does what it should, in a flight and in the menus.
- 📡 **The port and upstream's game fly a game over the network** and have the same game at
  every turn. One leaves, nobody listens, nobody comes: each ends at the title.
- 🐒 **Monkeys** press buttons at random while the compiler's memory checkers watch.
- 🔊 **The tune** starts on the right note, and nothing clips.
- 📦 **The payload** gives the Pager back what it took, however the game ends.

To run them yourself:

```bash
tests/setup         # once: the compiler and a container
tests/run           # about a minute
```

[tests/README.md](tests/README.md) says more.

## 🚧 Not done yet

- 📟 **It has not been on a real Pager yet.** All of the above was seen in the tests: the
  Pager's program runs there in an emulator of its processor. How it sounds, how the buttons
  feel and how fast it is, only a Pager can tell.
- 📡 **Nobody has flown a network game between two real Pagers yet.** The tests fly it
  between two programs on one machine. If you try it, please say how it went!

## 🔧 Hacking on it

| | |
|---|---|
| 🎮 `engine/src/` | SDL Sopwith |
| 📟 `engine/pager/` | everything that is the Pager's: screen, buttons, sound, lights, motor, menu |
| 📦 `payloads/` | the payload |
| 🛠️ `tools/` | packaging |
| 🧪 `tests/` | the tests |

`engine/Makefile.pager` also builds the game for your own computer and without a screen: it
then takes its buttons from the command line, or lets the pilot fly, and writes pictures to
files. That is how the films above were made.
[`pager_headless.c`](engine/pager/pager_headless.c) lists the options.

**More for your Pager:** [DOOM](https://github.com/lmacken/doom-pager),
[Duke Nukem 3D](https://github.com/lmacken/duke-pager),
[Redneck Rampage](https://github.com/lmacken/redneck-pager),
[Tyrian](https://github.com/lmacken/tyrian-pager),
[xscorch](https://github.com/lmacken/xscorch-pager) and
[Brogue](https://github.com/lmacken/brogue-pager).

## 📜 Licence

GNU GPL, [version 2](engine/COPYING.md) or later: the game, what was written for the Pager,
the tests and the tools. What you build is yours to pass on, under the same terms.

[LICENSE.txt](LICENSE.txt) says where each licence is, and [NOTICE.txt](NOTICE.txt) names
everybody whose work is in this.

Made by a fan, for nothing. WiFi Pineapple is a trademark of its owner, who has nothing to do
with it. 🍍

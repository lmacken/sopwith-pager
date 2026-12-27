# The tests

`tests/run` answers one question without a Pager: is this still Sopwith, and does it still
work? It takes about a minute, longer when everything has to be built first.

    tests/setup             # once: the compiler and a container (podman or docker)
    tests/run               # everything
    tests/run pilot net     # some of it
    NEW_GOLDEN=1 tests/run  # how the games look now is right from now on

It ends with status 0 when all is well, 1 when something is not, and 2 when the tests could
not run at all, for want of the compiler or the container. That is not a pass.

`tests/run` goes into the container by itself, where there is no network but the tests' own.
With `--here` it uses this machine's own `gcc`, `make`, `python3`, `shellcheck` and
`qemu-mipsel`.

## On GitHub

`.github/workflows/tests.yml` runs all of it for every push to `main` and for pull requests.
It keeps the zip that was built, and of a failed run what the games printed and the pictures
that they wrote.

## How a run works

The game is built with a second backend, `engine/pager/pager_headless.c`, in place of the
Pager's hardware. It has no panel, buttons or buzzer, and a clock of its own, so a run is
the same run every time, however slow the machine is. Buttons are pressed by a script, by a
monkey, or by the pilot of `engine/pager/pager_pilot.c`, which looks at the game and has the
seven buttons to answer with. What comes out of a run is a line for every so many pictures:
a hash of the picture, and where the game is.

There are four builds of that: for this machine, the same with the address and undefined
behaviour sanitizers, the same without any of the lines that were added to the game for the
Pager, and one for the Pager's processor, which runs in qemu.

## What is tested

| | |
|---|---|
| `engine` | without what is between `#ifdef PAGER` and `#endif`, every file of the game is upstream's, byte for byte (`upstream.sha256`), and each file with such lines is in `engine/UPSTREAM` |
| `upstream` | the pilot flies a novice's, an expert's and a game against the computer, in the port and in the game built without those lines: the same game at every turn. With the wide view off, the pictures of a flight are the same too |
| `mips` | the program for the Pager, in qemu, flies the pilot's game picture for picture like the one for this machine |
| `pilot` | with the buttons alone, two levels are won as a novice, without a crash, and one as an expert. Out of fuel or bombs, the pilot holds Power and takes *fly home*. With the sanitizers |
| `buttons` | in a flight: each button, the Pager's menu and that the game stands still under it, fly home, restart, end the game |
| `menus` | the Pager's settings are kept, the lamps go out with the lights off, the game's options go to its own file, a flight without the wide view is 320 wide, *quit to the Pager* ends the program |
| `keys` | the game's key bindings menu swaps pulling up and pulling down, and the plane obeys |
| `scores` | a game against the computer ends, and a name is written for the high scores with the D-pad |
| `keyboard` | a USB keyboard's keys are upstream's: a game is chosen, flown and ended with them |
| `maps` | each of upstream's other maps, flown by a monkey: the same game in the port and without its lines |
| `net` | the port and the game without its lines fly a game over the network, each with a pilot, and have the same game at every turn. The Pager's menu lies over such a flight, and the flight goes on, for both: seven seconds of it at one end, a setting and *fly home* at the other, and monkeys at the buttons. One leaves by that menu: both are at the title. Nobody listens: the game says so, and is at the title. Nobody comes: Red gives up |
| `monkeys` | twelve of them press buttons at random, 12000 pictures each, through menus, flights and the network's errors. With the sanitizers |
| `feel` | the motor runs for a hit and longer for a crash; the D-pad is green, blue, red and amber when it should be; Red's lamp goes out with the last bomb; off is off, and the game the same without them |
| `sound` | the title's tune is there, begins on upstream's note and does not clip; a flight has its sounds; three volumes, each louder; off is silent |
| `payload` | `payload.sh` with stand-ins for the Pager's commands and services: it stops and starts the right ones, in order, makes the screen bright for the game, and gives back the lights, the screen's light and the motor, whether the game ends, crashes or is stopped |
| `package` | the zip that `tools/package` makes has the program, the maps and the licences in it and nothing else |
| `device` | that very program, in qemu, with files for its panel, buttons and lights: it draws, buttons lead into a flight and to the Pager's menu, a button whose release the kernel lost is not held for ever, and it gives back what it took when it is told to stop |
| `scripts`, `docs` | shellcheck on the shell scripts; what the two READMEs link to is there |

Most games are also compared with `golden`: the hash of every picture that they showed.

What only a Pager can tell: how it sounds, how the buttons feel, and how fast it is.

## One thing that the sanitizers are not asked

Upstream's tune player looks a rest up in its table of seven notes and makes nothing of what
it finds there. `engine/Makefile.pager` turns that one check off for that one file.

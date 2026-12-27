#!/bin/bash
# Title: Sopwith
# Description: The biplane game of 1984: bomb their buildings, shoot down their planes
# Author: @lmacken
# Version: 1.0
# Category: Games

# SDL Sopwith 2.9.0, on the Pager. Everything it needs is in this folder;
# settings and high scores are kept here too.
#
# Copyright (C) 2026 Luke Macken. GNU General Public License version 2 or
# later; see COPYING.md, and NOTICE.txt for whose work is in the game.
#
#   D-pad down     pull up (a stick, pulled back)
#   D-pad up       pull down
#   D-pad right    accelerate
#   D-pad left     decelerate
#   Green          fire the gun
#   Red            drop a bomb
#   Power          flip the plane
#   Power, held    menu, and the game stands still: fly home, restart,
#                  sound, vibration, lights, the view, quit
#
#   In a menu: the D-pad chooses, Green takes, Red goes back. The game's own
#   menu (game options, key bindings) puts any of this on other buttons.
#
# With a file called mission.sop beside it, that is the mission flown (some
# are in "maps"). With an empty file called fpslog, the game writes down once
# a second how fast it runs: fps.log.

PAYLOAD_DIR="/root/payloads/user/games/sopwith"
[ -n "$_PAYLOAD_HOME" ] && [ -f "$_PAYLOAD_HOME/sopwith" ] && PAYLOAD_DIR="$_PAYLOAD_HOME"
GAME_LOG="${TMPDIR:-/tmp}/sopwith.log"
ENGINE="$PAYLOAD_DIR/sopwith"

# service: the Pager's own program is stopped for the game; ui: see below
: "${TAKEOVER:=service}"

# The screen's light goes up to this for the game, of 16, unless the Pager's own
# setting is higher: the game is thin lines on black.
: "${BRIGHT:=12}"

fail() {
    LOG red "ERROR: $1"
    command -v ERROR_DIALOG >/dev/null 2>&1 && ERROR_DIALOG "Sopwith: $1" >/dev/null 2>&1
    exit 1
}

cd "$PAYLOAD_DIR" || fail "$PAYLOAD_DIR not found"
[ -f "$ENGINE" ] || fail "the program sopwith not found"
chmod +x "$ENGINE"

# One at a time: a second one, started over ssh, would wake the Pager's own
# program under the first.
RUNS="${TMPDIR:-/tmp}/sopwith.pid"
if grep -qs sopwith "/proc/$(cat "$RUNS" 2>/dev/null)/cmdline"; then
    echo "Sopwith is running already" >&2
    exit 1
fi

# (no more and no longer lines than the Doom payload shows: 8 of 34)
LOG "SDL Sopwith
D-pad down/up=Pull up/down
Right/Left=Faster/slower
Green=Gun  Red=Bomb
Power=Flip  Hold Power=Menu
The menu flies you home
In menus: Green=OK  Red=Back
Press any button to start..."
WAIT_FOR_INPUT >/dev/null 2>&1

# >>> the screen, the buttons and the buzzer go to the game >>>
# The Pager's own program is stopped for the game and started again after it.
# Bluetooth and PineAP's scanning stop as well: they share one small processor
# with the game.
#
# TAKEOVER=ui, set ahead of these lines, is another way that firmware 1.1.2
# and later have: they hand the screen and the buttons to a payload
# (UI_TAKEOVER) and take them back (UI_RELEASE) with the Pager's program still
# running, and the web interface stays up. But its idle timers run on and see
# no buttons, the game having them: it dims the screen after dim_timeout and
# switches it off after lcd_timeout. If the Pager says no, its program is
# stopped after all.
#
# (INITD, LIGHTS, MOTOR, BACKLIGHT: where the services' scripts and those
# things are. The tests put stand-ins there.)
: "${INITD:=/etc/init.d}"
: "${LIGHTS:=/sys/class/leds}"
: "${MOTOR:=/sys/class/gpio/vibrator/value}"

# the lights as they are now, to put back afterwards
LEDS=$(for f in "$LIGHTS"/*-led*/brightness; do [ -f "$f" ] && echo "$f=$(cat "$f")"; done)
TOOK='' STOP='' GAME='' SPINNER=''

# the screen's light: as the Pager is set (now, it may be dimmed)
: "${BACKLIGHT:=/sys/class/backlight/backlight_pwm/brightness}"
LIGHT=$(uci -q get system.@pager[0].lcd_brightness 2>/dev/null || cat "$BACKLIGHT" 2>/dev/null)

# and which services run now: the others are not started after the game.
# (A script that does not know "running" shows its help and says yes.)
WERE=" "
for s in php8-fpm nginx pineapd bluetoothd; do
    "$INITD/$s" running >/dev/null 2>&1 && WERE="$WERE$s "
done
again() { case "$WERE" in *" $1 "*) "$INITD/$1" start 2>/dev/null & ;; esac; }

# However this script ends from here on, the Pager gets its screen and its
# services back, the motor is off and all lights are as they were.
restore() {
    trap - EXIT
    trap : HUP INT TERM         # (this is not to be interrupted)
    { echo 0 > "$MOTOR"; } 2>/dev/null
    for kv in $LEDS; do { echo "${kv##*=}" > "${kv%=*}"; } 2>/dev/null; done
    [ -n "$LIGHT" ] && { echo "$LIGHT" > "$BACKLIGHT"; } 2>/dev/null
    rm -f "$RUNS"
    # (it went with the Pager's program, if that was stopped)
    [ -z "$SPINNER" ] || [ -n "$TOOK" ] || STOP_SPINNER "$SPINNER" >/dev/null 2>&1
    if [ "$TOOK" = ui ]; then
        PINEAPPLE_PINEAPD_RESPAWN on >/dev/null 2>&1
        # (should the Pager's program not answer, starting it again gives
        # the screen back as well)
        UI_RELEASE >/dev/null 2>&1 || "$INITD/pineapplepager" restart 2>/dev/null
    elif [ "$TOOK" = service ]; then
        again php8-fpm
        again nginx
        "$INITD/pineapplepager" start 2>/dev/null &
        again pineapd
    fi
    again bluetoothd
    TOOK=
    trap - HUP INT TERM
}
trap restore EXIT
trap 'exit 1' HUP INT TERM

[ "$TAKEOVER" != service ] || SPINNER=$(START_SPINNER "Loading Sopwith..." 2>/dev/null)
"$INITD/bluetoothd" stop 2>/dev/null
if [ "${TAKEOVER:-ui}" != service ] && command -v UI_TAKEOVER >/dev/null 2>&1 && UI_TAKEOVER >/dev/null 2>&1; then
    TOOK=ui
    PINEAPPLE_PINEAPD_STOP >/dev/null 2>&1
else
    TOOK=service
    # (the web interface of firmware 1.x; later ones have these two only if
    # something has installed them)
    "$INITD/php8-fpm" stop 2>/dev/null
    "$INITD/nginx" stop 2>/dev/null
    "$INITD/pineapplepager" stop 2>/dev/null
    "$INITD/pineapd" stop 2>/dev/null
fi
sleep 0.5
[ "${LIGHT:-$BRIGHT}" -lt "$BRIGHT" ] 2>/dev/null && { echo "$BRIGHT" > "$BACKLIGHT"; } 2>/dev/null
# <<< from here on the Pager gets them back however this ends <<<

# The game runs beside this script, so that a signal for the script reaches it
# at once.
trap 'STOP=1; [ -z "$GAME" ] || kill -TERM "$GAME" 2>/dev/null' HUP INT TERM
ARGS=(--home "$PAYLOAD_DIR")
[ -e fpslog ] && ARGS+=(--fpslog "$GAME_LOG.fps")
[ -f mission.sop ] && ARGS+=(-m mission.sop)
"$ENGINE" "${ARGS[@]}" </dev/null >"$GAME_LOG" 2>&1 &
GAME=$!
echo "$GAME" > "$RUNS"
[ -z "$STOP" ] || kill -TERM "$GAME" 2>/dev/null
while wait "$GAME"; RC=$?; kill -0 "$GAME" 2>/dev/null; do :; done
[ -e fpslog ] && mv "$GAME_LOG.fps" fps.log 2>/dev/null

HOW=$TOOK
restore
# (0: left by its menu; 143: ended by a signal)
if [ $RC != 0 ] && [ -z "$STOP" ]; then
    LOG red "Sopwith stopped (exit $RC): $(tail -n 1 "$GAME_LOG")"
fi
if [ "$HOW" = service ] && [ -z "$STOP" ]; then
    LOG "Sopwith exited. Press any button..."
    WAIT_FOR_INPUT >/dev/null 2>&1
fi

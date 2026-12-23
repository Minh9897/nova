#!/bin/sh
# Host-simulator test for switching a film / Live LUT off and on in the live preview strip.
set -e
cd "$(dirname "$0")/../.."
mkdir -p out/sim
cc -O2 -w -DCUBE_HOST -o host/sim host/sim.c host/nm_mock.c src/gfx.c src/menu.c src/pages.c src/feat.c \
   src/looks.c src/assets.c src/lut3d.c src/cube.c src/opengate.c src/ui.c src/can.c src/filmdb.c src/lutc.c \
   src/g9menu.c src/s9menu.c src/i18n.c
cfgvals() { awk -v k="$2=" '/^cfg /{for(i=1;i<=NF;i++) if(index($i,k)==1) {sub(/^[^=]*=/,"",$i); print $i}}' "$1"; }
fail() { echo "FAIL: $1"; exit 1; }

# film shelf: DISP = Try live, right loads live, PLAY toggles off, right stays off while bypassed,
# PLAY applies the selected film, DISP exits and keeps it.
./host/sim out/sim "r0 T0 Q P Q R Q I K100 Q I R Q I K100 Q I P Q I" > out/sim/peek_toggle_film.log
set -- $(cfgvals out/sim/peek_toggle_film.log look)
[ $# -eq 5 ] || fail "film: expected 5 look values (got $#)"
[ "$1" -gt 0 ] && [ "$2" -eq 0 ] || fail "film: live load then PLAY did not toggle off ($1 -> $2)"
[ "$3" -eq 0 ] || fail "film: right while bypassed did not stay off ($3)"
[ "$4" -gt 0 ] && [ "$5" -eq "$4" ] || fail "film: PLAY/exit did not restore selected film ($4, $5)"

# DISP and half-press leave the strip and re-apply the selected film after a bypass.
./host/sim out/sim "r0 T0 Q P Q R Q K100 Q I P Q I" > out/sim/peek_toggle_exit.log
set -- $(cfgvals out/sim/peek_toggle_exit.log look)
[ $# -eq 2 ] && [ "$1" -eq 0 ] && [ "$2" -gt 0 ] || fail "film: DISP exit did not restore selected film"
./host/sim out/sim "r0 T0 Q P Q R Q K100 Q I H Q I" > out/sim/peek_toggle_close.log
set -- $(cfgvals out/sim/peek_toggle_close.log look)
[ $# -eq 2 ] && [ "$1" -eq 0 ] && [ "$2" -gt 0 ] || fail "film: half-press did not restore selected film"

# Live LUT: Peek, select a LUT, PLAY toggles off, arrow stays off while bypassed, PLAY applies selection, exit keeps it.
./host/sim out/sim "r0 T0 Q B Q R Q S Q P Q R R R R R Q I K100 Q I R Q I K100 Q I P Q I" > out/sim/peek_toggle_lut.log
set -- $(cfgvals out/sim/peek_toggle_lut.log lut)
[ $# -eq 5 ] || fail "LUT: expected 5 lut values (got $#)"
[ "$1" -gt 0 ] && [ "$2" -eq 0 ] && [ "$3" -eq 0 ] || fail "LUT: PLAY/right while bypassed did not stay off ($1, $2, $3)"
[ "$4" -gt 0 ] && [ "$5" -eq "$4" ] || fail "LUT: PLAY/exit did not restore selected LUT ($4, $5)"

# leaving the LUT strip while bypassed restores the selected LUT too.
./host/sim out/sim "r0 T0 Q B Q R Q S Q P Q R R R R R Q I K100 Q I P Q I" > out/sim/peek_toggle_lut_exit.log
set -- $(cfgvals out/sim/peek_toggle_lut_exit.log lut)
[ $# -eq 3 ] && [ "$1" -gt 0 ] && [ "$2" -eq 0 ] && [ "$3" -eq "$1" ] || fail "LUT: exit did not restore selected LUT"

# touch: tap Try live, then tap the name strip to toggle the selected film off and on.
./host/sim out/sim "r0 M1 T0 Q t640,420 Q I t360,420 Q I t360,420 Q I" > out/sim/peek_toggle_touch.log
set -- $(cfgvals out/sim/peek_toggle_touch.log look)
[ $# -eq 3 ] && [ "$1" -eq 0 ] && [ "$2" -gt 0 ] && [ "$3" -eq 0 ] || fail "touch: strip tap did not toggle ($1, $2, $3)"

echo "peek toggle simulator test: PASS"

#!/bin/sh
# Host-simulator test for film and Live LUT favorites (FAV shelf, Favorites LUT section, NOVA.CFG persistence).
set -e
cd "$(dirname "$0")/../.."
mkdir -p out/sim
cc -O2 -w -DCUBE_HOST -o host/sim host/sim.c host/nm_mock.c src/gfx.c src/menu.c src/pages.c src/feat.c \
   src/looks.c src/assets.c src/lut3d.c src/cube.c src/opengate.c src/ui.c src/can.c src/filmdb.c src/lutc.c \
   src/g9menu.c src/s9menu.c src/i18n.c
./host/sim out/sim "r0 f4 f10 f50 g1 g2 I A1 f4 g1 I f10 f50 g2 I B1 I" > out/sim/favorites_test.log
check() { grep -qF "$1" out/sim/favorites_test.log || { echo "FAIL: $1"; exit 1; }; }
check "favfilms=3 4 10 50 favluts=2 0 1"
check "favfilms=2 10 50 favluts=1 1"
# a saved NOVA profile carries the favorites and restores them
check "favfilms=0 favluts=0"
check "favfilms=3 4 10 50 favluts=2 0 1"
# keyboard flow: detail Favorite button toggles the selected shelf film
./host/sim out/sim "r0 f4 f10 T0 Q K100 Q D D S Q I" > out/sim/favorites_detail.log
grep -qF "favfilms=1 10" out/sim/favorites_detail.log || { echo "FAIL: film detail favorite toggle"; exit 1; }
# keyboard flow: PLAY toggles a favorite on the selected Live LUT row
./host/sim out/sim "r0 g1 T0 Q B Q R S Q D D D K100 I" > out/sim/favorites_lut.log
grep -qF "favluts=0" out/sim/favorites_lut.log || { echo "FAIL: LUT PLAY favorite toggle"; exit 1; }
echo "favorites simulator test: PASS"

#!/bin/sh
# Host-simulator test for film and Live LUT favorites (FAV shelf, Favorites LUT section, NOVA.CFG persistence).
set -e
cd "$(dirname "$0")/../.."
mkdir -p out/sim
cc -O2 -w -DCUBE_HOST -o host/sim host/sim.c host/nm_mock.c src/gfx.c src/menu.c src/pages.c src/feat.c \
   src/looks.c src/assets.c src/lut3d.c src/cube.c src/opengate.c src/ui.c src/can.c src/filmdb.c src/lutc.c \
   src/g9menu.c src/s9menu.c src/i18n.c
./host/sim out/sim 'r0 $z H b40 f4 f10 f50 g1 g2 I W b80 $oNOVA.CFG,out/sim/favorites.cfg' > out/sim/favorites_test.log
check() { grep -qF "$1" out/sim/favorites_test.log || { echo "FAIL: $1"; exit 1; }; }
check "favfilms=3 4 10 50 favluts=2 0 1"
# NOVA.CFG carries the favorites and restores them after a restart
./host/sim out/sim 'r0 $z $c,out/sim/favorites.cfg I' > out/sim/favorites_restart.log
grep -qF "favfilms=3 4 10 50 favluts=2 0 1" out/sim/favorites_restart.log || { echo "FAIL: favorites not restored from NOVA.CFG"; exit 1; }
# keyboard flow: detail Favorite button toggles the selected shelf film
./host/sim out/sim "r0 f4 f10 T0 Q K100 Q D D S Q I" > out/sim/favorites_detail.log
grep -qF "favfilms=1 10" out/sim/favorites_detail.log || { echo "FAIL: film detail favorite toggle"; exit 1; }
# keyboard flow: PLAY toggles a favorite on the selected Live LUT row
./host/sim out/sim "r0 g1 T0 Q B Q R S Q D D D K100 I" > out/sim/favorites_lut.log
grep -qF "favluts=0" out/sim/favorites_lut.log || { echo "FAIL: LUT PLAY favorite toggle"; exit 1; }
# Favorites are saved in star order, not pack order. Opening must not apply a LUT.
quick() {
    ./host/sim out/sim "r0 g2 g1 T0 Q B Q $2" > out/sim/favorites_quick.log
    got=$(awk -F' lut=' '/^cfg /{printf "%s%s",sep,$2; sep=" "}' out/sim/favorites_quick.log)
    [ "$got" = "$1" ] || { echo "FAIL: $2: expected LUTs '$1', got '$got'"; exit 1; }
}
# Home PLAY, SET, Peek past either end, then back to the active favorite.
quick "0 2 1 2 1 0" "K100 I S I P R I R I L I P B K100 S I"
# Switch from the full library, unstar both entries, and keep the last row in the full library.
quick "1 2 0" "R S K80000 D S I K100 S I K100 S I"
grep -qF "favluts=0" out/sim/favorites_quick.log || { echo "FAIL: removing last favorite"; exit 1; }
# Touch shortcut, second favorite, All LUTs, Favorites, first favorite.
quick "1 2" "M1 t300,34 Q t200,250 Q I t360,34 w12 t360,34 Q t200,170 Q I"
# No favorites: the shortcut must leave the full browser usable, including adding a first star.
NOVALUTS=/dev/null quick "1" "g2 g1 K100 D D D K100 K80000 S I"
echo "favorites simulator test: PASS"

#!/bin/sh
# Host-simulator test for settings profiles (Tools > Profiles, Fn "Profile: next").
set -e
cd "$(dirname "$0")/../.."
mkdir -p out/sim
cc -O2 -w -DCUBE_HOST -o host/sim host/sim.c host/nm_mock.c src/gfx.c src/menu.c src/pages.c src/feat.c \
   src/looks.c src/assets.c src/lut3d.c src/cube.c src/opengate.c src/ui.c src/can.c src/filmdb.c src/lutc.c \
   src/g9menu.c src/s9menu.c src/i18n.c
./host/sim out/sim "r0 Jguides=2 Jsafe=1 Jtheme=2 Jlook_strength=40 Jtouch=0 A1 Jguides=4 Jsafe=2 Jtheme=1 Jlook_strength=70 Jtouch=1 A2 I Jguides=0 Jsafe=0 Jtheme=0 Jlook_strength=100 Jtouch=1 B1 c I F c I Fb c I F c I r1 B1 I r0 I C1 I B2 I B1 I F I" > out/sim/profile_test.log
check() { grep -qF "$1" out/sim/profile_test.log || { echo "FAIL: $1"; exit 1; }; }
check "profile save 1 result 0"
check "profile save 2 result 0"
check "profile load 1 result 0"
check "profile next result 2"
check "profile prev result 1"
check "chip 1 P1"
check "chip 1 P2"
check "profile load 1 result -2"
check "profile delete 1 result 0"
check "profile load 1 result -3"
[ "$(grep -c '^cfg profile=1 guides=2 safe=1 look=0 strength=40 theme=2 touch=0' out/sim/profile_test.log)" -ge 1 ]
[ "$(grep -c '^cfg profile=2 guides=4 safe=2 look=0 strength=70 theme=1 touch=1' out/sim/profile_test.log)" -ge 5 ]
echo "profile simulator test: PASS"

#!/bin/sh
# Simulator regression test for Live LUT pack jumps and wrap scrolling.
set -e
cd "$(dirname "$0")/../.."
mkdir -p out/sim
PACK=out/sim/lut_pack.bin
python3 - "$PACK" <<'PY'
import struct, sys
rec = 2212
lut = [(b"INST %03d" % i, 7) for i in range(122)] + [(b"FUJI A", 8), (b"FUJI B", 8)]
out = bytearray(b"NLUT" + struct.pack("<HH", len(lut), rec))
for name, group in lut:
    r = bytearray(rec)
    r[:len(name)] = name
    r[20] = group
    out += r
open(sys.argv[1], "wb").write(out)
PY
cc -O2 -w -DCUBE_HOST -o host/sim host/sim.c host/nm_mock.c src/gfx.c src/menu.c src/pages.c src/feat.c \
  src/looks.c src/assets.c src/lut3d.c src/cube.c src/opengate.c src/ui.c src/can.c src/filmdb.c src/lutc.c \
  src/g9menu.c src/s9menu.c src/i18n.c
vals() { awk '/^cfg /{for(i=1;i<=NF;i++) if($i ~ /^lut=/){sub("lut=","",$i); print $i}}' "$1" | tr '\n' ' ' | sed 's/ $//'; }

# Pack jumps: RIGHT -> first VLog/NOVA, RIGHT -> first Instant, RIGHT -> first Fuji, LEFT -> first Instant;
# then down inside Instant and RIGHT again -> first Fuji. The long Instant->Fuji jump must settle.
NOVALUTS="$PACK" ./host/sim out/sim \
  "r0 T0 Q B Q R Q S Q R Q S Q I S Q R Q S Q I S Q R Q S Q I S Q L Q S Q I S Q D Q R Q S Q I b60 a" \
  > out/sim/lut_pack.log
v=$(vals out/sim/lut_pack.log)
[ "$v" = "125 1 123 1 123" ] || { echo "FAIL: expected pack jump lut values '125 1 123 1 123', got '$v'"; exit 1; }
grep -q '^anim=0$' out/sim/lut_pack.log || { echo "FAIL: pack jump animation stuck"; exit 1; }

# UP on the first row wraps to the last LUT and must snap/settle instead of looping forever.
NOVALUTS="$PACK" ./host/sim out/sim "r0 T0 Q B Q R Q S Q U b60 a S Q I" > out/sim/lut_pack_up.log
v=$(vals out/sim/lut_pack_up.log)
[ "$v" = "124" ] || { echo "FAIL: expected wrapped last LUT 124, got '$v'"; exit 1; }
grep -q '^anim=0$' out/sim/lut_pack_up.log || { echo "FAIL: UP wrap animation stuck"; exit 1; }
echo "lut pack navigation test: PASS"

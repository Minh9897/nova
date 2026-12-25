#!/bin/sh
# Deterministic host/simulator coverage for NOVA Recipe v1 (MINH-100).
set -e
cd "$(dirname "$0")/../.."
mkdir -p out/sim
R=out/sim/recipes
rm -rf "$R"; mkdir -p "$R"
python3 test/recipes/gen.py "$R" >/dev/null
PACK="$R/test_pack.bin"

cc -O2 -w -DCUBE_HOST -o host/sim host/sim.c host/nm_mock.c src/gfx.c src/menu.c src/pages.c src/feat.c \
  src/looks.c src/assets.c src/lut3d.c src/cube.c src/opengate.c src/ui.c src/can.c src/filmdb.c src/lutc.c \
  src/g9menu.c src/s9menu.c src/i18n.c

run() { name=$1; shift; NOVALUTS="${NOV:-$PACK}" ./host/sim out/sim "$1" > "$R/$name.log" 2>&1; }
run_nopack() { name=$1; shift; NOVALUTS=/dev/null ./host/sim out/sim "$1" > "$R/$name.log" 2>&1; }
fail() { echo "FAIL: $*"; exit 1; }
has() { log=$1; shift; for s in "$@"; do grep -qF -- "$s" "$R/$log.log" || fail "$log: missing '$s'"; done; }
hasre() { log=$1; re=$2; grep -qE -- "$re" "$R/$log.log" || fail "$log: missing /$re/"; }
hasnt() { log=$1; s=$2; ! grep -qF -- "$s" "$R/$log.log" || fail "$log: unexpected '$s'"; }
hwlines() { grep '^hw on=' "$R/$1.log"; }
cfgx_last() { grep '^cfgx ' "$R/$1.log" | tail -1; }
recipe_last() { grep '^recipe ' "$R/$1.log" | tail -1; }
state_line() { grep '^state ' "$R/$1.log" | sed -n "${2}p"; }
rslot_last() { grep "^rslot $2 " "$R/$1.log" | tail -1; }
writes_nova() { grep -c '^write a:\\NOVA\.' "$R/$1.log" || true; }

# ---------------------------------------------------------------- 1. negative vectors + numeric boundaries
for f in "$R"/neg/*.NVR; do
    b=$(basename "$f")
    extra=""
    err=""
    case "$b" in
        corrupt_cub.NVR) extra='$lCORRUP.CUB,out/sim/recipes/neg/CORRUP.CUB '; err="Invalid LUT file";;
        crc.NVR) err="Bad CRC";;
        trunc.NVR) err="Missing final LF";;
        version2.NVR) err="Bad header or version";;
        duplicate.NVR) err="Bad film line";;
        traversal.NVR) err="Bad card LUT stem";;
        strength101.NVR|leading_plus.NVR|leading_zero.NVR|overflow.NVR) err="Bad strength";;
        hue7.NVR) err="Bad hue";;
        vlog_film.NVR) err="V-Log base replaces the film";;
        neg_zero.NVR|space_value.NVR) err="Bad wb";;
        name_space.NVR) err="Bad name";;
        lower_crc.NVR) err="Bad CRC hex";;
        short_crc.NVR) err="Bad CRC line";;
        dup_builtin.NVR) err="Ambiguous built-in LUT";;
        dup_variant.NVR) err="Ambiguous variant name";;
        missing_asset.NVR) err="Missing LUT asset";;
        unknown_order.NVR) err="Bad variant line";;
        tone51.NVR) err="Bad tone";;
        tone31.NVR) err="Bad tone";;
        sat101.NVR) err="Bad sat";;
        hue25.NVR) err="Bad hue";;
        opacity101.NVR) err="Bad lut_opacity";;
        film_wb2.NVR) err="Bad film_wb";;
        wb13.NVR) err="Bad wb";;
        grain_type2.NVR) err="Bad grain";;
    esac
    script='r0 $lWARM.CUB,test/recipes/fixtures/WARM.CUB '"$extra"'$r1,'"$f"' $r8,test/recipes/fixtures/A.NVR $M b4 D b2 S $i'
    run "neg_$b" "$script"
    hasre "neg_$b" "^rslot 0 st=2 .*err=\[[^]]"
    if [ -n "$err" ]; then has "neg_$b" "err=[$err"; fi
    has "neg_$b" "recipe active=1 sel=0 pstate=0 applied=-1 entries=1 valid=1" "look=0 var=0 strength=100 lut=0 base=-1 opacity=100"
done

# ---------------------------------------------------------------- 2. A -> B -> cancel from a non-neutral baseline
run cancel 'r0 $z $r1,test/recipes/fixtures/A.NVR $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB Jguides=4 Jsafe=2 Jtheme=1 Jtouch=0 Jtexture=2 Jlook=3 Jlook_strength=40 Jlut=21 Jt_shadows=5 Jcm_s0=10 $P $T $I $hR1 $hR8 $hLWARM.CUB $M b4 $i $T b80 R b4 $i B b2 $i $T $I $hR1 $hR8 $hLWARM.CUB'
[ "$(hwlines cancel | sed -n '1p')" = "$(hwlines cancel | sed -n '3p')" ] || fail "cancel: baseline hw table not restored"
[ "$(hwlines cancel | sed -n '1p')" != "$(hwlines cancel | sed -n '2p')" ] || fail "cancel: preview did not change the hw table"
[ "$(grep '^cfgx ' "$R/cancel.log" | sed -n '1p')" = "cfgx look=4 var=0 strength=85 lut=0 base=-1 opacity=100 film_wb=1 wb=3,-1 grain=2,0 t=-10,12,-15,0,0,0 sat=8,0,0,-15,0,0,0,0 hue=0,0,0,0,0,-5,0,0" ] || fail "cancel: A preview cfg mismatch"
[ "$(grep '^cfgx ' "$R/cancel.log" | sed -n '2p')" = "cfgx look=4 var=0 strength=85 lut=55 base=0 opacity=35 film_wb=1 wb=3,-1 grain=2,0 t=-10,12,-15,0,0,0 sat=8,0,0,-15,0,0,0,0 hue=0,0,0,0,0,-5,0,0" ] || fail "cancel: B preview cfg mismatch"
[ "$(cfgx_last cancel)" = "cfgx look=3 var=0 strength=40 lut=21 base=0 opacity=100 film_wb=1 wb=0,0 grain=0,0 t=0,5,0,0,0,0 sat=10,0,0,0,0,0,0,0 hue=0,0,0,0,0,0,0,0" ] || fail "cancel: baseline cfg not restored"
has cancel "recipe active=0 sel=7 pstate=0 applied=-1" "valid=2"
[ "$(writes_nova cancel)" = "0" ] || fail "cancel: autosave wrote NOVA.CFG while browsing"
# recipe files and the LUT asset are byte-identical before/after
for pat in 'a:\NOVAREC\R1.NVR' 'a:\NOVAREC\R8.NVR' 'a:\LUTS\WARM.CUB'; do
    [ "$(grep -F "file $pat " "$R/cancel.log" | sort -u | wc -l)" = "1" ] || fail "cancel: $pat changed"
done
[ "$(grep '^nonlook ' "$R/cancel.log" | sed -n '1p')" = "$(grep '^nonlook ' "$R/cancel.log" | sed -n '2p')" ] || fail "cancel: non-look fields changed"
has cancel "nonlook guides=4 safe=2 theme=1 touch=0 opacity=100 hud=1 splash=3 rec_frame2=0 lmonod=0 cinelike=0 live=0 texture=2"
# no stills-grain hook calls while browsing/previewing
[ "$(grep '^grain calls ' "$R/cancel.log" | tail -1)" = "grain calls set=0 off=0 g9g=0 lvl=0" ] || fail "cancel: grain hooks touched by preview"

# ---------------------------------------------------------------- 3. B -> SET -> autosave -> restart
run persist1 'r0 $z $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 S b60 $i $T $oNOVA.CFG,out/sim/recipes/saved.NOVA.CFG'
has persist1 "recipe active=0 sel=7 pstate=0 applied=7 entries=1 valid=1 msg=Recipe applied"
[ "$(cfgx_last persist1)" = "cfgx look=4 var=0 strength=85 lut=55 base=0 opacity=35 film_wb=1 wb=3,-1 grain=2,0 t=-10,12,-15,0,0,0 sat=8,0,0,-15,0,0,0,0 hue=0,0,0,0,0,-5,0,0" ] || fail "persist1: B cfg mismatch"
grep -q '^write a:\\NOVA.CFG ' "$R/persist1.log" || fail "persist1: NOVA.CFG not autosaved after SET"
grep -q 'lut_opacity=35' "$R/saved.NOVA.CFG" || fail "persist1: LUT opacity not serialized"
grep -q 'lutbase.WARM.CUB=0' "$R/saved.NOVA.CFG" || fail "persist1: selected card LUT base not persisted"
! grep -q '^profile=' "$R/saved.NOVA.CFG" || fail "persist1: removed profile key serialized"
has persist1 "grain calls set=1 off=0 g9g=1 lvl=1"
run persist2 '$c,out/sim/recipes/saved.NOVA.CFG $lWARM.CUB,test/recipes/fixtures/WARM.CUB r0 $z $B b2 $i $T'
[ "$(cfgx_last persist2)" = "$(cfgx_last persist1)" ] || fail "persist2: cfg not restored after restart"
[ "$(hwlines persist2 | tail -1)" = "$(hwlines persist1 | tail -1)" ] || fail "persist2: hw table not restored after restart"
has persist2 "grain calls set=0 off=0 g9g=0 lvl=0"
[ "$(writes_nova persist2)" = "0" ] || fail "persist2: boot write not expected"

# old NOVA.CFG without lut_opacity: prior default 100
cat > "$R/old.cfg" <<'EOF'
look=4
look_strength=85
lut=55
lutname=WARM
guides=3
g9_fna_btn=2
g9_fna_fn=28
g9_fnb_btn=3
g9_fnb_fn=27
end
EOF
run oldcfg '$c,out/sim/recipes/old.cfg $lWARM.CUB,test/recipes/fixtures/WARM.CUB r0 $z $B b1 $i $T $I'
[ "$(cfgx_last oldcfg)" = "cfgx look=4 var=0 strength=85 lut=55 base=0 opacity=100 film_wb=1 wb=0,0 grain=0,0 t=0,0,0,0,0,0 sat=0,0,0,0,0,0,0,0 hue=0,0,0,0,0,0,0,0" ] || fail "oldcfg: missing lut_opacity did not default to 100"
has oldcfg "g9_fna_btn=2 g9_fna_fn=28 g9_fnb_btn=3 g9_fnb_fn=27"

# B -> A clearing the LUT
run clear 'r0 $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 S b10 $r1,test/recipes/fixtures/A.NVR $M b4 L b4 S b10 $i $T'
[ "$(cfgx_last clear)" = "cfgx look=4 var=0 strength=85 lut=0 base=-1 opacity=100 film_wb=1 wb=3,-1 grain=2,0 t=-10,12,-15,0,0,0 sat=8,0,0,-15,0,0,0,0 hue=0,0,0,0,0,-5,0,0" ] || fail "clear: A did not clear the LUT"
has clear "hw on=1"

# actual 35% table check (fixture film table is identity; compare composed bytes against id/WARM blend)
run b100 'r0 $r8,out/sim/recipes/pos/b100.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 $T'
run warm_solo 'r0 $r8,out/sim/recipes/pos/warm_solo.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 $T'
python3 - "$R/persist1.log" "$R/b100.log" "$R/warm_solo.log" <<'PY' || exit 1
import re, sys
def data(p):
    s = open(p).read(); m = re.findall(r'^hw on=1 hash=[0-9a-f]+ data=([0-9a-f]+)$', s, re.M)
    return bytes.fromhex(m[-1])
B, B100, W = data(sys.argv[1]), data(sys.argv[2]), data(sys.argv[3])
exp = bytearray(len(W))
for i, v in enumerate(W):
    node, c = divmod(i, 3); iy = node // 81; ib = (node // 9) % 9; ir = node % 9
    t = min(63, [iy, ib, ir][c] * 8)
    x = t + int((v - t) * 35 / 100)             # C truncation toward zero
    exp[i] = max(0, min(63, x))
assert bytes(exp) == B, '35% composed table mismatch'
assert B != B100, '35% table equals 100% table'
PY

run bounds 'r0 $r1,out/sim/recipes/pos/bounds.NVR $M b4 $i S b10 $i $T'
has bounds "rslot 0 st=1 name=[Boundary Case 1234567890] err=[] film=[-] lut=[Test LUT] opacity=0 base=0 look=0 var=0 strength=0"
has bounds "cfgx look=0 var=0 strength=0 lut=21 base=0 opacity=0 film_wb=0 wb=-12,12 grain=4,1 t=-50,50,-50,50,0,30 sat=-100,100,-100,100,-100,100,-100,100 hue=-24,24,-24,24,-24,24,-24,24"

# ---------------------------------------------------------------- 4. wrap R8 <-> R1 with gaps; single slot
run wrap 'r0 $r1,test/recipes/fixtures/A.NVR $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 $i L b4 $i R b4 $i X b4 $i'
[ "$(grep '^recipe ' "$R/wrap.log" | sed -n '1p' | sed 's/.*sel=\([0-9]*\).*/\1/')" = "0" ] || fail "wrap: initial selection not R1"
[ "$(grep '^recipe ' "$R/wrap.log" | sed -n '2p' | sed 's/.*sel=\([0-9]*\).*/\1/')" = "7" ] || fail "wrap: L did not wrap to R8"
[ "$(grep '^recipe ' "$R/wrap.log" | sed -n '3p' | sed 's/.*sel=\([0-9]*\).*/\1/')" = "0" ] || fail "wrap: R did not wrap to R1"
[ "$(grep '^recipe ' "$R/wrap.log" | sed -n '4p' | sed 's/.*sel=\([0-9]*\).*/\1/')" = "7" ] || fail "wrap: dial did not move to R8"
run single 'r0 $r5,test/recipes/fixtures/A.NVR $M b4 $i R b2 $i L b2 $i'
[ "$(grep '^recipe ' "$R/single.log" | sed -n '3p' | sed 's/.*sel=\([0-9]*\).*/\1/')" = "4" ] || fail "single: selection left R5"

# Quick cycling must not stop on a broken file. It is still inspectable via Down and touch.
run mixed 'r0 $r1,test/recipes/fixtures/A.NVR $r3,out/sim/recipes/neg/crc.NVR $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 X b4 $i L b4 D b3 S b2 $i P b2 R b4 $i S b2 $i'
[ "$(grep '^recipe ' "$R/mixed.log" | sed -n '1p')" = "recipe active=1 sel=7 pstate=2 applied=-1 entries=1 valid=2 msg=" ] || fail "mixed: dial stopped on broken R3"
grep '^recipe ' "$R/mixed.log" | sed -n '2p' | grep -q 'active=1 sel=2 pstate=0 applied=-1' || fail "mixed: diagnostic row committed or unreachable"
has mixed "recipe active=0 sel=7 pstate=0 applied=7"
run touch_last 'r0 M1 $r1,test/recipes/fixtures/A.NVR $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 t110,415 b4 $i t600,420 b4 $i'
has touch_last "recipe active=1 sel=7 pstate=2 applied=-1" "recipe active=0 sel=7 pstate=0 applied=7"

# ---------------------------------------------------------------- 5. no slots / all invalid / missing pack
run empty 'r0 $M b2 $i !recipes_empty B b2 $i'
has empty "recipe active=1 sel=0 pstate=0 applied=-1 entries=0 valid=0 msg=No recipes"
has empty "recipe active=0"
run allinvalid 'r0 $r1,out/sim/recipes/neg/crc.NVR $r2,out/sim/recipes/neg/trunc.NVR $r3,out/sim/recipes/neg/version2.NVR $r4,out/sim/recipes/neg/strength101.NVR $r5,out/sim/recipes/neg/hue7.NVR $r6,out/sim/recipes/neg/traversal.NVR $r7,out/sim/recipes/neg/duplicate.NVR $r8,out/sim/recipes/neg/vlog_film.NVR $M b4 $i R b2 $i S b2 $i !recipes_error B b2 $i'
has allinvalid "entries=1 valid=0" "look=0 var=0 strength=100 lut=0 base=-1 opacity=100"
[ "$(grep '^recipe ' "$R/allinvalid.log" | sed -n '2p' | sed 's/.*sel=\([0-9]*\).*/\1/')" = "1" ] || fail "allinvalid: arrow did not move between invalid slots"
has allinvalid "recipe active=0"
run_nopack missingpack 'r0 $r1,test/recipes/fixtures/A.NVR $r2,out/sim/recipes/pos/vlog_film.NVR $M b4 $i'
has missingpack "rslot 0 st=2 name=[Tokyo Sunset] err=[Missing film LUT pack"
has missingpack "rslot 1 st=1 name=[Vlog Film] err=[] film=[V-Log L (709 colour)] lut=[V-Log L lift]"
has missingpack "valid=1"

# ---------------------------------------------------------------- 6. noncanonical variant, built-in LUT, V-Log base/film, neutral clear, same names
run variant 'r0 $r1,out/sim/recipes/pos/variant_b.NVR $M b4 S b10 $i $T'
has variant "rslot 0 st=1 name=[Variant B] err=[] film=[Portrait 400] lut=[-] opacity=100 base=0 look=4 var=3 strength=100"
[ "$(cfgx_last variant)" = "cfgx look=4 var=3 strength=100 lut=0 base=-1 opacity=100 film_wb=0 wb=0,0 grain=0,0 t=0,0,0,0,0,0 sat=0,0,0,0,0,0,0,0 hue=0,0,0,0,0,0,0,0" ] || fail "variant: noncanonical variant not applied"
run builtin 'r0 Jlook=4 Jlook_strength=40 Jlut=21 Jt_shadows=9 Jcm_s2=8 $P $r1,out/sim/recipes/pos/builtin_lut.NVR $M b4 S b10 $i $T'
[ "$(cfgx_last builtin)" = "cfgx look=0 var=0 strength=100 lut=21 base=0 opacity=100 film_wb=0 wb=0,0 grain=0,0 t=0,0,0,0,0,0 sat=0,0,0,0,0,0,0,0 hue=0,0,0,0,0,0,0,0" ] || fail "builtin: built-in LUT/neutral clear mismatch"
has builtin "hw on=1"
run vlogbase 'r0 $r1,out/sim/recipes/pos/vlog_card.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 S b10 $i $T'
has vlogbase "rslot 0 st=1 name=[Vlog Card] err=[] film=[-] lut=[WARM.CUB] opacity=80 base=1 look=0 var=0 strength=100"
has vlogbase "cfgx look=0 var=0 strength=100 lut=55 base=1 opacity=80"
run vlogfilm 'r0 $r1,out/sim/recipes/pos/vlog_film.NVR $M b4 S b10 $i $T'
has vlogfilm "rslot 0 st=1 name=[Vlog Film] err=[] film=[V-Log L (709 colour)] lut=[V-Log L lift] opacity=100 base=0 look=96 var=0 strength=100"
has vlogfilm "cfgx look=96 var=0 strength=100 lut=54 base=0 opacity=100"
run dupnames 'r0 $r1,out/sim/recipes/pos/dup_name_a.NVR $r2,out/sim/recipes/pos/dup_name_b.NVR $M b4 $i R b4 $i'
has dupnames "valid=2" "recipe active=1 sel=0 pstate=2" "recipe active=1 sel=1 pstate=2" "rslot 0 st=1 name=[Same Name]" "rslot 1 st=1 name=[Same Name]"

# ---------------------------------------------------------------- 7. missing/corrupt asset on commit, changed card, forced read failure
run missing_commit 'r0 $z $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 $i $yWARM.CUB S b2 $i $T'
has missing_commit "recipe active=1 sel=7 pstate=0 applied=-1 entries=1 valid=0"
hasre missing_commit "^rslot 7 st=2 .*err=\[Missing LUT asset"
has missing_commit "cfgx look=0 var=0 strength=100 lut=0 base=-1 opacity=100"
run corrupt_commit 'r0 $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 $i $lWARM.CUB,out/sim/recipes/neg/CORRUP.CUB S b2 $i'
has corrupt_commit "recipe active=1 sel=7 pstate=0 applied=-1 entries=1 valid=0"
hasre corrupt_commit "^rslot 7 st=2 .*err=\[Invalid LUT file"
has corrupt_commit "cfgx look=0 var=0 strength=100 lut=0 base=-1 opacity=100"
run changed 'r0 $z $r1,test/recipes/fixtures/A.NVR $T $M b4 $i $r1,out/sim/recipes/pos/updated.NVR S b2 $i $T R b4 $i S b10 $i $T'
hasre changed "^recipe active=1 sel=0 pstate=0 applied=-1 entries=1 valid=1 msg=Recipe changed"
has changed "rslot 0 st=1 name=[Updated Look]"
[ "$(hwlines changed | sed -n '1p')" = "$(hwlines changed | sed -n '2p')" ] || fail "changed: failed stale commit did not restore baseline hw"
[ "$(cfgx_last changed)" = "cfgx look=4 var=3 strength=50 lut=0 base=-1 opacity=100 film_wb=0 wb=0,0 grain=0,0 t=0,7,0,0,0,0 sat=0,0,0,0,0,0,0,0 hue=0,0,0,0,0,0,0,0" ] || fail "changed: refreshed recipe did not commit"
run forced 'r0 $r1,test/recipes/fixtures/A.NVR $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $f1,1 $M b4 $i'
has forced "rslot 0 st=3 name=[] err=[Unreadable file]" "rslot 7 st=1" "valid=1"
run forced_commit 'r0 $r1,test/recipes/fixtures/A.NVR $M b4 $i $f1,1 S b2 $i $T'
has forced_commit "recipe active=1 sel=0 pstate=0 applied=-1 entries=1 valid=0"
has forced_commit "rslot 0 st=3 name=[] err=[Unreadable file]"
has forced_commit "cfgx look=0 var=0 strength=100 lut=0 base=-1 opacity=100"

# ---------------------------------------------------------------- 8. recording guards + mid-preview cancel
# half-press, filesystem loss and file removal mid-preview restore the original look
run halfpress 'r0 $z $r1,test/recipes/fixtures/A.NVR $T $M b4 $i H b2 $i $T'
has halfpress "recipe active=1" "recipe active=0"
[ "$(hwlines halfpress | sed -n '1p')" = "$(hwlines halfpress | sed -n '2p')" ] || fail "halfpress: look not restored"
run fs_lost 'r0 $z $r1,test/recipes/fixtures/A.NVR $T $M b4 $i $g0 b2 $i $T'
has fs_lost "recipe active=1" "recipe active=0"
[ "$(hwlines fs_lost | sed -n '1p')" = "$(hwlines fs_lost | sed -n '2p')" ] || fail "fs_lost: look not restored"
run card_removed 'r0 $z $r1,test/recipes/fixtures/A.NVR $T $M b4 $i $x1 b2 $i $T B b2 $i'
has card_removed "recipe active=1" "entries=0 valid=0 msg=No recipes" "recipe active=0"
[ "$(hwlines card_removed | sed -n '1p')" = "$(hwlines card_removed | sed -n '2p')" ] || fail "card_removed: look not restored"
run rec_entry 'r1 $M $i'
has rec_entry "menu_recipe_open result -2" "recipe active=0" "entries=0 valid=0"
run rec_interrupt 'r0 $r1,test/recipes/fixtures/A.NVR $T $M b4 $i r1 b2 $i $T'
has rec_interrupt "recipe active=1" "recipe active=0"
[ "$(hwlines rec_interrupt | sed -n '1p')" = "$(hwlines rec_interrupt | sed -n '2p')" ] || fail "rec_interrupt: look not restored"
[ "$(cfgx_last rec_interrupt)" = "cfgx look=0 var=0 strength=100 lut=0 base=-1 opacity=100 film_wb=1 wb=0,0 grain=0,0 t=0,0,0,0,0,0 sat=0,0,0,0,0,0,0,0 hue=0,0,0,0,0,0,0,0" ] || fail "rec_interrupt: baseline cfg not restored"
run rec_commit 'r0 $r1,test/recipes/fixtures/A.NVR $M b4 r1 S b2 $i'
has rec_commit "recipe active=0 sel=0 pstate=0 applied=-1 entries=1 valid=1"
[ "$(cfgx_last rec_commit)" = "cfgx look=0 var=0 strength=100 lut=0 base=-1 opacity=100 film_wb=1 wb=0,0 grain=0,0 t=0,0,0,0,0,0 sat=0,0,0,0,0,0,0,0 hue=0,0,0,0,0,0,0,0" ] || fail "rec_commit: look mutated while recording"

# ---------------------------------------------------------------- 9. Fn mapping round-trip + old Fn index migration + Tools entry
run fn_save 'r0 $z b4 Jg9_fna_btn=2 Jg9_fna_fn=28 Jg9_fnb_btn=3 Jg9_fnb_fn=27 $G H W b40 $I $oNOVA.CFG,out/sim/recipes/fn.cfg'
has fn_save "g9_fna_btn=2 g9_fna_fn=28 g9_fnb_btn=3 g9_fnb_fn=27"
grep -q 'g9_fna_fn=28' "$R/fn.cfg" || fail "fn_save: recipe Fn option not serialized"
run fn_restart '$c,out/sim/recipes/fn.cfg $z r0 $I $G H $kA $i b3 $i'
has fn_restart "g9_fna_btn=2 g9_fna_fn=28 g9_fnb_btn=3 g9_fnb_fn=27" "fncode A result 1"
# callback only flagged work; the picker opens later in NOVA's task
[ "$(grep '^recipe ' "$R/fn_restart.log" | sed -n '1p' | sed 's/.*active=\([01]\).*/\1/')" = "0" ] || fail "fn_restart: Fn callback opened picker synchronously"
[ "$(grep '^recipe ' "$R/fn_restart.log" | sed -n '2p' | sed 's/.*active=\([01]\).*/\1/')" = "1" ] || fail "fn_restart: Fn action did not open picker from NOVA task"
# old NOVA.CFG with profile= marker: removed 28/29 map to None, old recipe 30 maps to 28
cat > "$R/oldprofile.cfg" <<'EOF'
profile=2
guides=3
g9_fna_btn=2
g9_fna_fn=28
g9_fnb_btn=3
g9_fnb_fn=30
end
EOF
run oldprofile '$c,out/sim/recipes/oldprofile.cfg $z r0 $I'
has oldprofile "guides=3" "g9_fna_btn=2 g9_fna_fn=0 g9_fnb_btn=3 g9_fnb_fn=28"
run tools 'r0 $r1,test/recipes/fixtures/A.NVR T6 Q D S Q $i'
has tools "recipe active=1" "rslot 0 st=1 name=[Tokyo Sunset]"
run touch 'r0 M1 $r1,test/recipes/fixtures/A.NVR $M b4 t100,118 Q t600,395 Q $i'
has touch "recipe active=0" "recipe active=0 sel=0 pstate=0 applied=0 entries=1 valid=1 msg=Recipe applied"
[ "$(cfgx_last touch)" = "cfgx look=4 var=0 strength=85 lut=0 base=-1 opacity=100 film_wb=1 wb=3,-1 grain=2,0 t=-10,12,-15,0,0,0 sat=8,0,0,-15,0,0,0,0 hue=0,0,0,0,0,-5,0,0" ] || fail "touch: Set button did not commit"
run shots 'r0 $r1,test/recipes/fixtures/A.NVR $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 S b20 $M b4 !recipes_normal'
# direct picker via $M with menu closed (simulates Fn direct entry)
run direct 'r0 $r1,test/recipes/fixtures/A.NVR H $M $i b4 $i'
has direct "menu_recipe_open result 0" "recipe active=1 sel=0 pstate=2"
# Fn2 from a picker opened from the S9 menu returns to the S9 screen, not live view
run s9_back 'r0 E1 H $r1,test/recipes/fixtures/A.NVR Z4,6,1,2 b2 $s S b4 $s $i B b4 $s $i'
[ "$(state_line s9_back 1)" = "state menu_screen=-1 s9open=1 deleg=0 ov=0 ssp=-1 native=-1 s9state=0x106402 s9label=[Recipes]" ] || fail "s9_back: initial S9 Tools screen mismatch"
[ "$(state_line s9_back 2)" = "state menu_screen=6 s9open=1 deleg=0 ov=0 ssp=-1 native=-1 s9state=0x106402 s9label=[Recipes]" ] || fail "s9_back: recipe did not open over S9"
[ "$(state_line s9_back 3)" = "state menu_screen=-1 s9open=1 deleg=0 ov=0 ssp=-1 native=-1 s9state=0x106402 s9label=[Recipes]" ] || fail "s9_back: Fn2 did not return to S9 Tools screen"
has s9_back "recipe active=1 sel=0 pstate=2 applied=-1 entries=1 valid=1" "recipe active=0 sel=0 pstate=0 applied=-1 entries=1 valid=1"
run s9_touch_back 'r0 E1 H $r1,test/recipes/fixtures/A.NVR Z4,6,1,2 b2 S b4 t52,32 b4 $s $i'
has s9_touch_back "state menu_screen=-1 s9open=1" "recipe active=0 sel=0 pstate=0 applied=-1"
# leaving the S9 menu after the picker must not leave NOVA's classic menu stuck on Recipes
run s9_exit_classic 'r0 E1 H $r1,test/recipes/fixtures/A.NVR Z4,6,1,2 b2 S b4 B b4 H b2 $c b2 $s'
case "$(state_line s9_exit_classic 1)" in *"menu_screen=0 "*"s9open=0 "*) ;; *) fail "s9_exit_classic: held MENU did not open NOVA Home";; esac
# closing a picker opened from live view must reset the NOVA menu stack to Home
run recipe_close 'r0 H $r1,test/recipes/fixtures/A.NVR $M b4 $s B b4 $s $c b2 $s $i'
case "$(state_line recipe_close 1)" in *"menu_screen=6 "*) ;; *) fail "recipe_close: picker did not open";; esac
case "$(state_line recipe_close 2)" in *"menu_screen=-1 "*) ;; *) fail "recipe_close: Fn2 did not close picker";; esac
case "$(state_line recipe_close 3)" in *"menu_screen=0 "*) ;; *) fail "recipe_close: classic menu reopened stale recipe screen";; esac
has recipe_close "recipe active=0 sel=0 pstate=0 applied=-1 entries=1 valid=1"

# ---------------------------------------------------------------- 11. peek strip: live selection, PLAY bypass, exit restores
BASE="cfgx look=0 var=0 strength=100 lut=0 base=-1 opacity=100 film_wb=1 wb=0,0 grain=0,0 t=0,0,0,0,0,0 sat=0,0,0,0,0,0,0,0 hue=0,0,0,0,0,0,0,0"
A_CFG="cfgx look=4 var=0 strength=85 lut=0 base=-1 opacity=100 film_wb=1 wb=3,-1 grain=2,0 t=-10,12,-15,0,0,0 sat=8,0,0,-15,0,0,0,0 hue=0,0,0,0,0,-5,0,0"
B_CFG="cfgx look=4 var=0 strength=85 lut=55 base=0 opacity=35 film_wb=1 wb=3,-1 grain=2,0 t=-10,12,-15,0,0,0 sat=8,0,0,-15,0,0,0,0 hue=0,0,0,0,0,-5,0,0"
rline() { grep '^recipe ' "$R/peek.log" | sed -n "${1}p"; }
cline() { grep '^cfgx ' "$R/peek.log" | sed -n "${1}p"; }
run peek 'r0 $z $r1,test/recipes/fixtures/A.NVR $r8,test/recipes/fixtures/B.NVR $lWARM.CUB,test/recipes/fixtures/WARM.CUB $M b4 $i P b2 $i K100 b2 $i K100 b4 $i R b4 $i K100 b2 $i L b2 $i K100 b4 $i B b4 $i B b4 $i'
[ "$(rline 1)" = "recipe active=1 sel=0 pstate=2 applied=-1 entries=1 valid=2 msg=" ] || fail "peek: initial preview state mismatch: $(rline 1)"
[ "$(rline 2)" = "recipe active=1 sel=0 pstate=2 applied=-1 entries=1 valid=2 msg=" ] || fail "peek: DISP changed the preview: $(rline 2)"
[ "$(rline 3)" = "recipe active=1 sel=0 pstate=0 applied=-1 entries=1 valid=2 msg=" ] || fail "peek: PLAY did not bypass the preview: $(rline 3)"
[ "$(rline 4)" = "recipe active=1 sel=0 pstate=2 applied=-1 entries=1 valid=2 msg=" ] || fail "peek: PLAY did not restore the preview: $(rline 4)"
[ "$(rline 5)" = "recipe active=1 sel=7 pstate=2 applied=-1 entries=1 valid=2 msg=" ] || fail "peek: right in strip did not step to R8: $(rline 5)"
[ "$(rline 6)" = "recipe active=1 sel=7 pstate=0 applied=-1 entries=1 valid=2 msg=" ] || fail "peek: PLAY did not bypass R8: $(rline 6)"
[ "$(rline 7)" = "recipe active=1 sel=0 pstate=0 applied=-1 entries=1 valid=2 msg=" ] || fail "peek: left while bypassed did not step to R1: $(rline 7)"
[ "$(rline 8)" = "recipe active=1 sel=0 pstate=2 applied=-1 entries=1 valid=2 msg=" ] || fail "peek: PLAY did not preview R1 again: $(rline 8)"
[ "$(rline 9)" = "recipe active=1 sel=0 pstate=2 applied=-1 entries=1 valid=2 msg=" ] || fail "peek: Fn2 left the picker instead of the strip: $(rline 9)"
[ "$(rline 10)" = "recipe active=0 sel=0 pstate=0 applied=-1 entries=1 valid=2 msg=" ] || fail "peek: second Fn2 did not close the picker: $(rline 10)"
[ "$(cline 1)" = "$A_CFG" ] || fail "peek: initial cfg mismatch: $(cline 1)"
[ "$(cline 2)" = "$A_CFG" ] || fail "peek: DISP changed the cfg: $(cline 2)"
[ "$(cline 3)" = "$BASE" ] || fail "peek: bypass did not restore the baseline cfg: $(cline 3)"
[ "$(cline 4)" = "$A_CFG" ] || fail "peek: PLAY did not re-apply R1: $(cline 4)"
[ "$(cline 5)" = "$B_CFG" ] || fail "peek: stepping to R8 did not preview it: $(cline 5)"
[ "$(cline 6)" = "$BASE" ] || fail "peek: bypass on R8 did not restore the baseline cfg: $(cline 6)"
[ "$(cline 7)" = "$BASE" ] || fail "peek: left while bypassed changed the look: $(cline 7)"
[ "$(cline 8)" = "$A_CFG" ] || fail "peek: PLAY did not re-apply R1 after bypassed stepping: $(cline 8)"
[ "$(cline 9)" = "$A_CFG" ] || fail "peek: Fn2 strip exit did not restore R1: $(cline 9)"
[ "$(cline 10)" = "$BASE" ] || fail "peek: closing the picker did not restore the baseline cfg: $(cline 10)"
[ "$(hwlines peek | sed -n '1p')" = "$(hwlines peek | tail -1)" ] || fail "peek: hardware table not restored on close"

run peek_half 'r0 $z $r1,test/recipes/fixtures/A.NVR $M b4 P b2 K100 b2 H b2 $i'
has peek_half "recipe active=0 sel=0 pstate=0 applied=-1 entries=1 valid=1"
[ "$(cfgx_last peek_half)" = "$BASE" ] || fail "peek_half: half-press while bypassed did not restore the baseline cfg"

run peek_touch 'r0 M1 $z $r1,test/recipes/fixtures/A.NVR $M b4 t550,20 b2 t360,420 b2 $i t360,420 b2 $i'
has peek_touch "recipe active=1 sel=0 pstate=0" "recipe active=1 sel=0 pstate=2"
[ "$(grep '^cfgx ' "$R/peek_touch.log" | sed -n '1p')" = "$BASE" ] || fail "peek_touch: tapping the strip did not bypass R1"
[ "$(cfgx_last peek_touch)" = "$A_CFG" ] || fail "peek_touch: tapping the strip did not restore R1"

echo "recipe simulator test: PASS"

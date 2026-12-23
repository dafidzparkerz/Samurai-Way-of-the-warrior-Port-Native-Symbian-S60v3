#!/bin/bash
# build_symbian.sh [e6|all]: dist/Samurai_S60v3.sisx (E72, E63, E71 ...) or with e6 dist/Samurai_E6_640x480.sisx
# (Nokia E6: Symbian^3, 640 x 480, touch, no soft keys; macro E6), with the game data in it (for the owner's own phone: never publish it).
# Both have the same UID, so one replaces the other.
# One program for every phone: the engine is in it twice (symbian/src/eng: with the VFP float unit for the E72,
# without it for the E63 / E71) and the launcher picks the copy the phone can run.
# Machine paths can be put in ./local.env: SYMBIAN_ENV (script that sets EPOCROOT and PATH), SIGNKEY (.cer/.key without extension)
set -e; cd "$(dirname "$0")"; R=$(pwd); [ -f local.env ] && . ./local.env
. "${SYMBIAN_ENV:-$HOME/symbian/env.sh}"; E=${EPOCROOT%/}/epoc32; mkdir -p build dist
[ -f data/main.pak ] || { echo "pack the game data first (tools/pack.py), see README.md"; exit 1; }
one() {   # one(e6|normal)
MODE=$1; OUT=Samurai_S60v3.sisx; MAP=samurai; IDS=
M=symbian/group/samurai.mmp; cp $M build/mmp.keep; trap "cp $R/build/mmp.keep $R/$M" EXIT
if [ $MODE = e6 ]; then
    OUT=Samurai_E6_640x480.sisx; MAP=samurai_e6; IDS=$'\n[0x1028315F], 0, 0, 0, {"S60ProductID"}\n[0x20022E6D], 0, 0, 0, {"Symbian^3ProductID"}'
    echo 'MACRO           E6' >> $M
fi
# the shell and the soft engine copy are built again when the mode changes (the objects do not know the macro)
[ "$(cat build/last_mode 2>/dev/null)" = $MODE ] || (cd symbian/group; bldmake bldfiles; abld clean gcce urel samurai) > build/symbian_clean.log 2>&1 || true
rm -f $E/release/gcce/urel/samurai.exe
(cd symbian/group; bldmake bldfiles; abld build gcce urel) > build/symbian.log 2>&1 || true
cp build/mmp.keep $M; trap - EXIT
grep -iE "error|undefined ref" build/symbian.log | head -60 || true
[ -f $E/release/gcce/urel/samurai.exe ] || { tail -30 build/symbian.log; exit 1; }
echo $MODE > build/last_mode
cp $E/release/gcce/urel/samurai.exe.map build/$MAP.map 2>/dev/null || true
P=symbian/sis/samurai.pkg
cat > $P <<P
&EN
#{"Samurai WotW"},(0xE0A7B00B),1,0,0
%{"Port"}
:"Port"
[0x101F7961], 0, 0, 0, {"S60ProductID"}
[0x102032BE], 0, 0, 0, {"S60ProductID"}
[0x102752AE], 0, 0, 0, {"S60ProductID"}$IDS
"$E/release/gcce/urel/samurai.exe" - "!:\\sys\\bin\\samurai.exe"
"$E/data/z/resource/apps/samurai.rsc" - "!:\\resource\\apps\\samurai.rsc"
"$E/data/z/resource/apps/samurai_aif.mbm" - "!:\\resource\\apps\\samurai_aif.mbm"
"$E/data/z/private/10003a3f/apps/samurai_reg.rsc" - "!:\\private\\10003a3f\\import\\apps\\samurai_reg.rsc"
P
for f in data/*.pak data/*.mp3 data/*.bin; do echo "\"$R/$f\" - \"!:\\data\\samurai\\$(basename $f)\"" >> $P; done
K=${SIGNKEY:-/home/df/airstrike-port/symbian/sis/selfsigned}
(cd symbian/sis; makesis samurai.pkg samurai.sis; signsis samurai.sis $R/dist/$OUT $K.cer $K.key; rm -f samurai.sis); ls -l $R/dist/$OUT
}
case "$1" in e6) one e6;; all) one normal; one e6;; *) one normal;; esac

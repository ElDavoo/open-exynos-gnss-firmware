#!/usr/bin/env bash
# usage: run.sh NAME SECONDS [BLOCK...]  - records the original's hardware accesses into out/NAME.bin (starts with the first access)
cd "$(dirname "$(realpath "$0")")/.."; N=$1; S=$2; shift 2
set -e; python3 -I trace/build.py ${IMAGE:-vendor.bin} out/traced.bin "$@"; set +e; adb push out/traced.bin /data/local/tmp/kg/ >/dev/null 2>&1
adb shell "am force-stop com.android.gpstest.osmdroid; cd /data/local/tmp/kg; dmesg -C; (timeout $((S+6)) ./kgnss traced.bin -o ${ORBITS:-orbits.rnx} -z Europe/Rome -t $((S+3)) -c -q $EXTRA > tr.log 2>&1 &) ; sleep $S; ./kep shm 0x100000 0x100000 tr.bin; sleep 4; dmesg | grep kepler | tail -3"
adb pull /data/local/tmp/kg/tr.bin out/$N.bin >/dev/null 2>&1; adb pull /data/local/tmp/kg/tr.log out/$N.log >/dev/null 2>&1
python3 -I trace/show.py out/$N.bin 1 ${SHOW:-30}; grep -v 'satellites 0' out/$N.log | head -${LOGL:-25} | cut -c1-130

#!/bin/sh
# Build DOSTAK16.EXE (8088+, real mode) with Open Watcom and Watt-32 (large model).
# Usage: sh build16.sh SRC_DIR WATT_ROOT OUT_DIR       (WATCOM must be set)
set -e
S=$1; W=$2; O=$3
mkdir -p "$O"; cd "$O"
for f in dostak core dnet dosplat uitext forms util cot radio zipw; do
  wcc -q -bt=dos -ml -0 -zt256 -za99 -os -wx -i="$S" -i="$W/inc" -fo=$f.obj "$S/$f.c"
done
wlink option quiet system dos option stack=16384 option map=DOSTAK16.MAP name DOSTAK16.EXE \
  file { dostak.obj core.obj dnet.obj dosplat.obj uitext.obj forms.obj util.obj cot.obj radio.obj zipw.obj } \
  library "$W/lib/wattcpwl.lib"

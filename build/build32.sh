#!/bin/sh
# Build DOSTAK.EXE (386+, 32-bit protected mode, CauseWay DOS extender bound in) with Open Watcom.
# Usage: sh build32.sh SRC_DIR WATT_ROOT BEARSSL_DIR OUT_DIR    (WATCOM must be set; BEARSSL_DIR patched
#        with patch_bearssl.py first). Needs cwstub.exe from Open Watcom's binw directory.
set -e
S=$1; W=$2; B=$3; O=$4
mkdir -p "$O/bssl"; cd "$O"
cp "$WATCOM/binw/cwstub.exe" .
if [ ! -f bearssl32.lib ]; then
  for f in $(find "$B/src" -name '*.c'); do
    o=bssl/$(echo "$f" | sed "s|$B/src/||; s|/|_|g; s|\.c$|.obj|")
    wcc386 -q -bt=dos -za99 -ox -3r -DBR_RDRAND=0 -DBR_AES_X86NI=0 -DBR_SSE2=0 -DBR_USE_WIN32_RAND=0 \
      -DBR_USE_WIN32_TIME=0 -DBR_USE_UNIX_TIME=0 -DBR_USE_URANDOM=0 -DBR_POWER8=0 -DBR_INT128=0 \
      -DBR_UMUL128=0 -DBR_64=0 -I"$B/inc" -I"$B/src" -fo="$o" "$f"
  done
  wlib -q -b -n bearssl32.lib $(ls bssl/*.obj | sed 's/^/+/')
fi
for f in dostak core dnet dosplat uitext forms util cot radio zipw overlay conn gfx tiles32 ui32 chan pkg route roaddl rt32; do
  wcc386 -q -bt=dos -za99 -os -3r -wx -i="$S" -i="$W/inc" -i="$B/inc" -fo=$f.obj "$S/$f.c"
done
wcc386 -q -bt=dos -za99 -os -3r -w0 -i="$S" -fo=stbimg.obj "$S/stbimg.c"
wcc386 -q -bt=dos -za99 -ox -3r -w0 -i="$S" -i="$B/inc" -fo=ta.obj "$S/ta.c"
wlink option quiet system causeway option stack=65536 option map=DOSTAK.MAP name DOSTAK.EXE \
  file { dostak.obj core.obj dnet.obj dosplat.obj uitext.obj forms.obj util.obj cot.obj radio.obj zipw.obj chan.obj pkg.obj route.obj roaddl.obj rt32.obj \
         overlay.obj conn.obj gfx.obj tiles32.obj ui32.obj stbimg.obj ta.obj } \
  library "$W/lib/wattcpwf.lib" library bearssl32.lib

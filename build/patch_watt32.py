#!/usr/bin/env python3
"""Set the Watt-32 features DOS TAK needs (edits src/config.h in your own Watt-32 checkout):
   16-bit large model: DHCP + multicast, no debug module (saves memory below 640 KB)
   32-bit Watcom flat:  DHCP, BSD sockets, multicast, fragments, DNS only (smaller EXE)
Usage: patch_watt32.py /path/to/Watt-32"""
import sys, os
p = os.path.join(sys.argv[1], 'src', 'config.h')
s = open(p).read()
old16 = "#if !defined(OPT_DEFINED) && defined(__LARGE__)\n  #define USE_DEBUG\n  #define OPT_DEFINED"
new16 = "#if !defined(OPT_DEFINED) && defined(__LARGE__)\n  #define USE_DHCP\n  #define USE_MULTICAST\n  #define OPT_DEFINED"
if old16 in s: s = s.replace(old16, new16)
elif new16 not in s: sys.exit('patch_watt32: large-model block not found')
anchor = "/*\n * For other large models define these options:\n */"
if 'DOSTAK_TRIM' not in s:
    if anchor not in s: sys.exit('patch_watt32: anchor not found')
    s = s.replace(anchor, """/*
 * DOS TAK: lean 32-bit Watcom build (DHCP, BSD sockets, multicast, DNS only).
 */
#if !defined(OPT_DEFINED) && defined(__WATCOMC__) && defined(__386__)
  #define USE_DHCP
  #define USE_BSD_API
  #define USE_BSD_FATAL
  #define USE_MULTICAST
  #define USE_FRAGMENTS
  #define USE_BIND
  #define USE_LOOPBACK
  #define OPT_DEFINED
  #define DOSTAK_TRIM
#endif

""" + anchor, 1)
    s = s.replace("#if defined(__DJGPP__) || defined(__HIGHC__) || defined(WATCOM386) || \\\n    defined(DMC386) || defined(_WIN32) || defined(_WIN64)",
                  "#if (defined(__DJGPP__) || defined(__HIGHC__) || defined(WATCOM386) || \\\n    defined(DMC386) || defined(_WIN32) || defined(_WIN64)) && !defined(DOSTAK_TRIM)")
open(p, 'w').write(s)
print('Watt-32 config.h set for DOS TAK')

#!/usr/bin/env python3
"""Make BearSSL compile with Open Watcom: replace two non-constant
aggregate initializers in src/ssl/ssl_engine.c with plain assignments.
Usage: patch_bearssl.py /path/to/BearSSL   (edits the tree in place)"""
import sys, re, os
p = os.path.join(sys.argv[1], 'src', 'ssl', 'ssl_engine.c')
s = open(p).read()
pat = re.compile(r'br_tls_prf_seed_chunk seed\[2\] = \{\s*\{ cc->(\w+), sizeof cc->\w+ \},\s*\{ cc->(\w+), sizeof cc->\w+ \}\s*\};\n\n(\s*)iprf = ')
def rep(m):
    a, b, ind = m.group(1), m.group(2), m.group(3)
    return ('br_tls_prf_seed_chunk seed[2];\n\n'
            f'{ind}seed[0].data = cc->{a}; seed[0].len = sizeof cc->{a};\n'
            f'{ind}seed[1].data = cc->{b}; seed[1].len = sizeof cc->{b};\n'
            f'{ind}iprf = ')
s2, n = pat.subn(rep, s)
if n != 2 and 'seed[0].data' not in s:
    sys.exit('patch_bearssl: expected 2 initializers, found %d' % n)
open(p, 'w').write(s2)
print('patched', n)

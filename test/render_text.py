#!/usr/bin/env python3
"""Render a DOS TAK SCREEN.DAT (char/attribute cells) to PNG with the VGA 8x16 font."""
import os, sys
from PIL import Image
PAL=[(0,0,0),(0,0,170),(0,170,0),(0,170,170),(170,0,0),(170,0,170),(170,85,0),(170,170,170),
     (85,85,85),(85,85,255),(85,255,85),(85,255,255),(255,85,85),(255,85,255),(255,255,85),(255,255,255)]
font=open(sys.argv[3] if len(sys.argv)>3 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'VGA16.FNT'),'rb').read()
d=open(sys.argv[1],'rb').read(); w,h=d[0],d[1]; cells=d[2:]
img=Image.new('RGB',(w*9,h*16)); px=img.load()
for y in range(h):
    for x in range(w):
        ch=cells[(y*w+x)*2]; at=cells[(y*w+x)*2+1]
        fg=PAL[at&15]; bg=PAL[(at>>4)&7]
        for r in range(16):
            bits=font[ch*16+r]
            for c in range(9):
                on = (bits>>(7-c))&1 if c<8 else ((bits&1) if 0xC0<=ch<=0xDF else 0)
                px[x*9+c,y*16+r]=fg if on else bg
img.save(sys.argv[2])

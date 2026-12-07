#!/usr/bin/env python3
"""Synthetic test tiles for DOS TAK (the sandbox cannot reach USGS): terrain tint, contours, a river, roads.
Serves /tiles/{layer}/{z}/{y}/{x} as JPEG (PNG with alpha for the hydro layer)."""
import http.server, io, math, sys, functools
from PIL import Image, ImageDraw
import numpy as np
def merc(lat, lon, z):
    n = 256 * 2 ** z; x = (lon + 180) / 360 * n
    y = (1 - math.log(math.tan(math.radians(lat)) + 1 / math.cos(math.radians(lat))) / math.pi) / 2 * n
    return x, y
RIVER = [(39.262, -106.06), (39.245, -106.03), (39.232, -106.012), (39.218, -105.995), (39.205, -105.97), (39.19, -105.94)]
ROADS = [[(39.30, -106.003), (39.15, -105.996)], [(39.2245, -106.08), (39.2255, -105.90)], [(39.23, -106.0), (39.27, -105.95)]]
def height(wx, wy, z):
    s = 2 ** (14 - z)
    X = wx * s / 400.0; Y = wy * s / 400.0
    return 3000 + 220 * np.sin(X * 1.3) * np.cos(Y * 1.1) + 140 * np.sin(X * 2.9 + Y * 1.7) + 60 * np.cos(X * 5.1 - Y * 3.3)
@functools.lru_cache(maxsize=512)
def tile(layer, z, x, y):
    if layer == 'USGSHydroCached':
        img = Image.new('RGBA', (256, 256), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        pts = [merc(a, b, z) for a, b in RIVER]
        d.line([(px - x * 256, py - y * 256) for px, py in pts], fill=(40, 110, 220, 230), width=max(2, z - 10))
        b = io.BytesIO(); img.save(b, 'PNG'); return b.getvalue(), 'image/png'
    xs = np.arange(256) + x * 256; ys = np.arange(256) + y * 256
    WX, WY = np.meshgrid(xs, ys); H = height(WX, WY, z)
    if layer == 'USGSImageryOnly':
        g = (H - 2700) / 600
        rgb = np.stack([90 + 60 * g, 100 + 40 * g, 60 + 30 * g], -1)
        rgb += np.random.RandomState(x * 7 + y * 13 + z).randint(-18, 18, rgb.shape)
    elif layer == 'USGSShadedReliefOnly':
        gy, gx = np.gradient(H); sh = np.clip(180 + (gx - gy) * 6, 60, 255)
        rgb = np.stack([sh, sh, sh], -1)
    else:
        t = (H - 2750) / 500
        rgb = np.stack([235 - 25 * t, 238 - 10 * t, 222 - 30 * t], -1)
        step = 40 if z >= 13 else 80
        lines = (np.abs(((H + step / 2) % step) - step / 2) < (1.2 if z >= 12 else 0.9))
        idx = (np.abs(((H + 100) % 200) - 100) < 1.6)
        rgb[lines] = [176, 140, 96]; rgb[idx] = [150, 110, 70]
    img = Image.fromarray(np.clip(rgb, 0, 255).astype('uint8'), 'RGB'); d = ImageDraw.Draw(img)
    if layer == 'USGSTopo':
        for r in ROADS:
            pts = [merc(a, b, z) for a, b in r]
            d.line([(px - x * 256, py - y * 256) for px, py in pts], fill=(120, 120, 120), width=max(2, z - 11))
        pts = [merc(a, b, z) for a, b in RIVER]
        d.line([(px - x * 256, py - y * 256) for px, py in pts], fill=(90, 150, 230), width=max(2, z - 11))
        for k in range(1, 4):
            d.line([(k * 64, 0), (k * 64, 255)], fill=(205, 205, 195)); d.line([(0, k * 64), (255, k * 64)], fill=(205, 205, 195))
    b = io.BytesIO(); img.save(b, 'JPEG', quality=80); return b.getvalue(), 'image/jpeg'
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def do_GET(self):
        p = self.path.split('/')
        try:
            layer, z, y, x = p[2], int(p[3]), int(p[4]), int(p[5])
            body, ct = tile(layer, z, x, y); code = 200
        except Exception as ex:
            body, ct, code = str(ex).encode(), 'text/plain', 404
        self.send_response(code); self.send_header('Content-Type', ct); self.send_header('Content-Length', str(len(body)))
        self.end_headers(); self.wfile.write(body)
http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1]) if len(sys.argv) > 1 else 18090), H).serve_forever()

import http.server, json, urllib.parse, re, threading, sys
TOWN = open('town.json').read()
def enc(v):
    v = ~(v << 1) if v < 0 else (v << 1); out = ''
    while v >= 0x20: out += chr((0x20 | (v & 0x1f)) + 63); v >>= 5
    return out + chr(v + 63)
def poly(pts):
    la = lo = 0; s = ''
    for a, b in pts:
        A, B = round(a * 1e5), round(b * 1e5); s += enc(A - la) + enc(B - lo); la, lo = A, B
    return s
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def send(self, code, body):
        b = body.encode(); self.send_response(code); self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        m = re.match(r'/route/v1/driving/([-\d.]+),([-\d.]+);([-\d.]+),([-\d.]+)', self.path)
        print('GET', self.path, flush=True)
        if not m: return self.send(404, '{}')
        lo1, la1, lo2, la2 = map(float, m.groups())
        mid = (la1, lo2)
        r = {"code": "Ok", "routes": [{"geometry": poly([(la1, lo1), mid, (la2, lo2)]), "duration": 300, "distance": 2000,
             "legs": [{"steps": [
               {"distance": 900, "name": "Mock Road", "maneuver": {"type": "depart", "location": [lo1, la1], "bearing_after": 90}},
               {"distance": 1100, "name": "Test Street", "ref": "SR 9", "maneuver": {"type": "turn", "modifier": "left", "location": [lo2, la1]}},
               {"distance": 0, "name": "", "maneuver": {"type": "arrive", "location": [lo2, la2]}}]}]}]}
        self.send(200, json.dumps(r))
    def do_POST(self):
        n = int(self.headers.get('Content-Length', 0)); q = urllib.parse.parse_qs(self.rfile.read(n).decode())['data'][0]
        print('POST', q[:120], flush=True)
        if 'out bb' in q:
            if '"Testland"' in q: return self.send(200, '{"elements":[{"type":"relation","id":1,"bounds":{"minlat":38.6,"minlon":-106.4,"maxlat":40.2,"maxlon":-105.3}}]}')
            return self.send(200, '{"elements":[]}')
        m = re.search(r'\(([-\d.]+),([-\d.]+),([-\d.]+),([-\d.]+)\)', q)
        s, w, nn, e = map(float, m.groups())
        if s <= 39.2326 and nn >= 39.22 and w <= -105.9839 and e >= -106.0: return self.send(200, TOWN)
        return self.send(200, '{"elements":[]}')
http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()

import os
#!/usr/bin/env python3
"""Mock TAK Server for DOS TAK tests: plain TCP (and TLS on a second port with --tls).
Sends demo contacts around Fairplay, CO, a chat, a 911 alert and a drawing; logs what the client sends."""
import socket, ssl, sys, time, threading, datetime
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 18089
TLSPORT = int(sys.argv[2]) if len(sys.argv) > 2 else 0
LOG = open('mock.log', 'w', buffering=1)
def t(off=0): return (datetime.datetime.utcnow() + datetime.timedelta(seconds=off)).strftime('%Y-%m-%dT%H:%M:%S.000Z')
def sa(uid, cs, lat, lon, team='Cyan', typ='a-f-G-U-C'):
    return (f'<event version="2.0" uid="{uid}" type="{typ}" time="{t()}" start="{t()}" stale="{t(300)}" how="m-g">'
            f'<point lat="{lat}" lon="{lon}" hae="3000" ce="10" le="10"/><detail>'
            + (f'<contact callsign="{cs}" endpoint="*:-1:stcp"/><__group name="{team}" role="Team Member"/>' if typ == 'a-f-G-U-C' and not uid.startswith('FEED') else f'<contact callsign="{cs}"/>')
            + '</detail></event>')
def chat(frm, text):
    return (f'<event version="2.0" uid="GeoChat.MOCK-1.All Chat Rooms.{int(time.time()*1000)}" type="b-t-f" time="{t()}" start="{t()}" stale="{t(3600)}" how="h-g-i-g-o">'
            f'<point lat="39.23" lon="-105.99" hae="0" ce="9999999" le="9999999"/><detail><__chat chatroom="All Chat Rooms" id="All Chat Rooms" senderCallsign="{frm}">'
            f'<chatgrp uid0="MOCK-1" uid1="All Chat Rooms" id="All Chat Rooms"/></__chat><link uid="MOCK-1" type="a-f-G-U-C" relation="p-p"/>'
            f'<remarks source="BAO.F.ATAK.MOCK-1" to="All Chat Rooms" time="{t()}">{text}</remarks></detail></event>')
ALERT = lambda: (f'<event version="2.0" uid="MOCK-3-9-1-1" type="b-a-o-tbl" time="{t()}" start="{t()}" stale="{t(120)}" how="m-g">'
                 f'<point lat="39.2201" lon="-106.0102" hae="0" ce="10" le="10"/><detail><link uid="MOCK-3" type="a-f-G-U-C" relation="p-p"/>'
                 f'<contact callsign="BRAVO-3-Alert"/><emergency type="911 Alert">BRAVO-3</emergency></detail></event>')
DRAW = lambda: (f'<event version="2.0" uid="MOCK-DRAW-1" type="u-d-f" time="{t()}" start="{t()}" stale="{t(3600)}" how="h-e">'
                f'<point lat="39.225" lon="-106.0" hae="0" ce="9999999" le="9999999"/><detail>'
                f'<link point="39.2290,-106.0080,0"/><link point="39.2290,-105.9920,0"/><link point="39.2210,-105.9920,0"/><link point="39.2210,-106.0080,0"/><link point="39.2290,-106.0080,0"/>'
                f'<strokeColor value="-65536"/><strokeWeight value="3.0"/><contact callsign="Search Area A"/></detail></event>')
def serve(c, a, tag):
    LOG.write(f'{tag} connect {a}\n')
    c.settimeout(0.5)
    events = [sa('MOCK-1', 'ALPHA-1', 39.2269, -106.0005), sa('MOCK-2', 'MEDIC-2', 39.2335, -105.9830, 'Red'),
              sa('MOCK-3', 'BRAVO-3', 39.2201, -106.0102, 'Yellow'), sa('MOCK-4', 'UAS-4', 39.2410, -106.0200, 'Green'),
              sa('MOCK-5', 'OP-NORTH', 39.2480, -105.9950, 'Blue', 'a-n-G'), sa('MOCK-H', 'Roadblock', 39.2150, -105.9700, 'Cyan', 'a-h-G'), sa('FEED-APRS1', 'KD0ABC-9', 39.2380, -105.9600),
              DRAW(), chat('ALPHA-1', 'Radio check from ALPHA-1, how copy?')]
    for e in events: c.sendall(e.encode()); time.sleep(0.2)
    start = time.time(); sentAlert = False; buf = b''
    while time.time() - start < 120:
        try:
            d = c.recv(65536)
            if not d: break
            buf += d
            while b'</event>' in buf:
                i = buf.index(b'</event>') + 8
                ev = buf[:i].decode('utf-8', 'replace'); buf = buf[i:]
                kind = 'CHAT' if 'b-t-f' in ev else 'SA' if 'a-f-G-U-C' in ev else 'OTHER'
                LOG.write(f'{tag} RX {kind}: {ev[:700]}\n')
        except socket.timeout: pass
        except Exception as ex: LOG.write(f'{tag} err {ex}\n'); break
        if os.environ.get('MOCK_GROUPCHANGE') and not getattr(serve, 'gc_' + tag, False) and time.time() - start > 12:
            setattr(serve, 'gc_' + tag, True)
            c.sendall(b"<?xml version='1.0' encoding='UTF-8' standalone='yes'?><event how='h-g-i-g-o' type='t-x-g-c' version='2.0' ><point ce='9999999' le='9999999' hae='0' lat='0' lon='0' /><detail><link relation='p-p' /></detail></event>")
            LOG.write(f'{tag} sent group change\n')
        if not sentAlert and time.time() - start > 6:
            c.sendall(ALERT().encode()); sentAlert = True; LOG.write(f'{tag} sent alert\n')
        if int(time.time() - start) % 10 == 0:
            for e in events[:6]:
                try: c.sendall(e.encode())
                except Exception: pass
            time.sleep(1)
    c.close()
def listen(port, ctx=None):
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(('127.0.0.1', port)); s.listen(5)
    while True:
        c, a = s.accept()
        if ctx:
            try: c = ctx.wrap_socket(c, server_side=True)
            except Exception as ex: LOG.write(f'TLS handshake failed: {ex}\n'); continue
        threading.Thread(target=serve, args=(c, a, 'TLS' if ctx else 'TCP'), daemon=True).start()
threading.Thread(target=listen, args=(PORT,), daemon=True).start()
if TLSPORT:
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(sys.argv[3], sys.argv[4])
    if len(sys.argv) > 5: ctx.verify_mode = ssl.CERT_REQUIRED; ctx.load_verify_locations(sys.argv[5])
    threading.Thread(target=listen, args=(TLSPORT, ctx), daemon=True).start()
time.sleep(float(sys.argv[6]) if len(sys.argv) > 6 else 150)

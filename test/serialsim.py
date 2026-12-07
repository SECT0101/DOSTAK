#!/usr/bin/env python3
"""GPS (NMEA on COM1) + KISS TNC (COM2) simulator for DOS TAK tests through DOSBox-X nullmodem sockets."""
import socket, time, math, threading, datetime, sys
LOG = open('serial.log', 'w', buffering=1)
def nmea(s):
    c = 0
    for ch in s: c ^= ord(ch)
    return f'${s}*{c:02X}\r\n'
def gps(port, secs):
    s = socket.create_connection(('127.0.0.1', port))
    lat, lon, hdg, spd = 39.2311, -105.9789, 45.0, 13.4
    t0 = time.time()
    while time.time() - t0 < secs:
        now = datetime.datetime.utcnow()
        la = abs(lat); lo = abs(lon)
        las = f'{int(la):02d}{(la - int(la)) * 60:07.4f}'; los = f'{int(lo):03d}{(lo - int(lo)) * 60:07.4f}'
        hh = now.strftime('%H%M%S.00'); dd = now.strftime('%d%m%y')
        s.sendall(nmea(f'GPRMC,{hh},A,{las},N,{los},W,{spd/0.514444:.1f},{hdg:.1f},{dd},,,A').encode())
        s.sendall(nmea(f'GPGGA,{hh},{las},N,{los},W,1,08,0.9,3000.0,M,0,M,,').encode())
        d = spd / 111320.0
        lat += d * math.cos(math.radians(hdg)); lon += d * math.sin(math.radians(hdg)) / math.cos(math.radians(lat))
        time.sleep(1)
def ax_addr(call, last):
    c, _, ssid = call.partition('-'); c = c.upper().ljust(6)[:6]
    return bytes(ord(x) << 1 for x in c) + bytes([0x60 | ((int(ssid or 0) & 15) << 1) | (1 if last else 0)])
def kiss(src, dst, info):
    fr = ax_addr(dst, False) + ax_addr(src, True) + b'\x03\xf0' + info.encode()
    fr = fr.replace(b'\xdb', b'\xdb\xdd').replace(b'\xc0', b'\xdb\xdc')
    return b'\xc0\x00' + fr + b'\xc0'
def tnc(port, secs):
    s = socket.create_connection(('127.0.0.1', port)); s.settimeout(0.5)
    t0 = time.time(); sent = 0; buf = b''
    while time.time() - t0 < secs:
        if sent == 0 and time.time() - t0 > 3:
            s.sendall(kiss('N0CALL-7', 'TAK', 'T98S|RADIO-UID-1|RELAY-7|39.23900|-105.96200|Green|RTO|90|0.0')); sent = 1
        if sent == 1 and time.time() - t0 > 6:
            s.sendall(kiss('N0CALL-7', 'TAK', 'T98C|m001|RADIO-UID-1|RELAY-7|*|Relay up on 145.050, how copy?')); sent = 2
        try:
            d = s.recv(4096)
            if d:
                buf += d
                while buf.count(b'\xc0') >= 2:
                    a = buf.index(b'\xc0'); b = buf.index(b'\xc0', a + 1)
                    fr = buf[a + 1:b]; buf = buf[b:]
                    if len(fr) > 16:
                        fr = fr[1:].replace(b'\xdb\xdc', b'\xc0').replace(b'\xdb\xdd', b'\xdb')
                        src = ''.join(chr(x >> 1) for x in fr[7:13]).strip()
                        i = 14
                        while not (fr[i - 1] & 1): i += 7
                        LOG.write(f'TNC RX from {src}: {fr[i + 2:].decode(errors="replace")}\n')
        except socket.timeout: pass
secs = float(sys.argv[1]) if len(sys.argv) > 1 else 60
time.sleep(4)
threading.Thread(target=gps, args=(15001, secs), daemon=True).start()
threading.Thread(target=tnc, args=(15002, secs), daemon=True).start()
time.sleep(secs)

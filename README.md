# DOS TAK – a TAK client for DOS

<p align="center">
  <img src="docs/logo-32.png" width="260" alt="DOS TAK 32-bit shield">
  <img src="docs/logo-16.png" width="260" alt="DOS TAK 16-bit shield">
</p>

[![Buy Me a Coffee](https://img.shields.io/badge/Buy_me_a_coffee-support-FFDD00?logo=buymeacoffee&logoColor=black)](https://www.buymeacoffee.com/sect0101)

**A TAK client for MS-DOS.** Two programs that fit on one floppy, with no installer and nothing else to load besides a packet driver. They talk to ATAK, WinTAK, iTAK, TAK98 and TAK Server over mesh, TLS and packet radio.

- **`DOSTAK.EXE`** – 32-bit (386 or better): a VESA map screen in TAK98's layout
- **`DOSTAK16.EXE`** – 16-bit (any PC from an 8088 up, about 365 KB of memory): a text screen

> Current version: 1.0.0. Formerly called TAKDOS.

Sister project of [TAK98](https://github.com/SECT0101/TAK98) for Windows 98. Also see [TAK XP](https://github.com/SECT0101/TAKXP) for Windows XP tablets.

## Screenshots

Positions and contacts are demo data. The map tiles are synthetic test tiles.

| Map, contacts and chat | GPS, track-up and trail | Night mode | DOSTAK16 text screen |
|---|---|---|---|
| ![Map screen](docs/screenshots/DOSTAK-map.png) | ![GPS track-up](docs/screenshots/DOSTAK-gps.png) | ![Night mode](docs/screenshots/DOSTAK-night.png) | ![DOSTAK16](docs/screenshots/DOSTAK16-text.png) |

## Features

| | DOSTAK.EXE (386+) | DOSTAK16.EXE (8088+) |
|---|---|---|
| Screen | 800×600 VESA map (640×480 / 1024×768), text fallback | 80×25 or 80×50 text (MDA, CGA, EGA, VGA) |
| Mesh SA, chat, direct messages | ✓ | ✓ |
| TAK Server | TLS 1.2 with client certificates, or plain TCP | plain TCP |
| Server channels (turn on and off) | ✓ | – |
| Certificate enrollment and expiry warning | ✓ | – |
| Packet radio (KISS TNC) and gateway | ✓ | ✓ |
| GPS (NMEA on COM1–COM4) | ✓ | ✓ |
| Contacts and map items | separate tabs, 400 entries; choose and order the columns | separate tabs, 40 entries; choose and order the columns |
| Alerts, markers, geofences | ✓, each alert with its own sound setting | ✓ |
| Maps | USGS Topo, Imagery, Shaded Relief + Hydrography; your own tile server; offline area download | – |
| Map tools | follow, track-up, night mode, dark theme, names on the map all / auto (no overlaps) / off, rings, range & bearing, trails, drawing, navigation, MGRS go-to | – |
| Routing | road directions online (OSRM) or offline from OpenStreetMap road data, off-road legs, TAK routes sent and received, map tiles saved along the route | – |
| KML / KMZ / CoT import | ✓ | – |
| Mouse and touchscreen | ✓ | ✓ |

The packet radio format is the same as TAK98's, so DOS TAK and TAK98 hear each other. Offline road data (the `ROADS` folder) is shared with TAK98 too.

## Requirements

| | |
|---|---|
| OS | MS-DOS 5+ or FreeDOS (DOSTAK16: DOS 3.3+). On Windows 98, *Restart in MS-DOS mode* |
| CPU / RAM | DOSTAK: 386, 4 MB+ (DOS extender built in). DOSTAK16: 8088, 640 KB |
| Video (map) | VESA with 800×600 or 640×480 in 65,536 colors |
| Network | a DOS packet driver: Ethernet card, or SLIP over a serial cable to a router or Pi |
| GPS / radio (optional) | NMEA 0183 GPS and a KISS TNC on serial ports |

## Quick start

1. Download `DOSTAK-v1.0.0.zip` from the latest release and copy the `DOSTAK` folder to `C:\DOSTAK`.
2. Load your packet driver, for example `NE2000 0x60 10 0x300`, and check `WATTCP.CFG` (DHCP by default).
3. Run `DOSTAK` (or `DOSTAK16`), press **F2**, and set your callsign, team, the TAK Server (`tak.example.com`, port `8089`) and the GPS port.
4. Set *Local time minus UTC* in F2. DOS keeps local time, and a wrong offset makes markers go stale at once.

`DOSTAK /TEXT` forces the text screen, `/50` uses 50 lines, `/NONET` starts without the network.

Coming from TAKDOS? The first time it runs, DOS TAK reads `TAKDOS.INI`, keeps your settings and device ID, and saves to `DOSTAK.INI` from then on.

### Converting TAK certificates

DOS TAK reads PEM files, the same three as TAK98. Make them from your `.p12` files on any modern PC (add `-legacy` with OpenSSL 3):

```
openssl pkcs12 -in truststore-root.p12 -nokeys -out CA.PEM
openssl pkcs12 -in user.p12 -clcerts -nokeys -out CLIENT.PEM
openssl pkcs12 -in user.p12 -nocerts -nodes -out CLIENT.KEY
```

The key is stored without a password. Give the laptop its own certificate that you can revoke, in a limited group. Or enroll from F2 with a username and password, and DOS TAK makes its own key and certificate.

## Repository layout

```
DOSTAK.EXE, DOSTAK16.EXE # the 32-bit and 16-bit programs (same files as on the release)
WATTCP.CFG               # network settings for the packet driver (DHCP by default)
src/                     # C source shared by both programs, plus the 32-bit map screen
build/                   # build scripts, Watt-32 and BearSSL patches, BUILD.TXT
test/                    # mock TAK Server, tile and routing servers, GPS/TNC simulator
docs/
├── README.TXT           # the full user guide (also in the release zip)
├── licenses/            # Watt-32, BearSSL, stb_image, Open Watcom and Mozilla CA license texts
├── screenshots/         # demo-data screenshots
├── logo-32.png, logo-16.png
└── social-preview.png   # link preview image
.github/
└── FUNDING.yml          # Buy Me a Coffee (Sponsor button)
```

## Building

Cross-compiled on Linux with Open Watcom v2, against Watt-32 (TCP/IP) and BearSSL (TLS):

```
sh build/build_all.sh /path/to/openwatcom /path/to/Watt-32 /path/to/BearSSL OUT
```

You also need Python 3, mono and DOSBox-X (Watt-32 makes its error tables with a small DOS program). The script patches Watt-32 and BearSSL for Open Watcom, builds both Watt-32 libraries, then links `DOSTAK.EXE` (flat 32-bit, CauseWay extender) and `DOSTAK16.EXE` (16-bit large model). With Open Watcom installed in `/opt/watcom` the result is byte-for-byte the same as the released EXEs; see `build/BUILD.TXT`. The test tools in `test/` (mock TAK Server, tile and routing servers, GPS and TNC simulators) run the programs in DOSBox-X.

## Documentation

`docs/README.TXT` is the full user guide, the same file that ships next to the EXEs. Third-party license texts are in `docs/licenses/`.

## Credits

- [Watt-32](https://github.com/gvanem/Watt-32) by Erick Engelke, Gisle Vanem and others
- [BearSSL](https://bearssl.org/) by Thomas Pornin, MIT license
- [stb_image](https://github.com/nothings/stb) by Sean Barrett, public domain / MIT
- [Open Watcom](https://github.com/open-watcom/open-watcom-v2) C runtime and the CauseWay DOS extender
- Root certificates (32-bit): the [Mozilla CA list](https://wiki.mozilla.org/CA), MPL 2.0 (`docs/licenses/MOZILLA-CA.TXT`)
- Map data: U.S. Geological Survey, The National Map (public domain)
- Road data: © OpenStreetMap contributors, ODbL. Online directions: OSRM

## Legal

Use these programs only on networks and radio frequencies you own or are authorized to use, and follow your local radio rules (amateur operation: your callsign on every transmission, nothing encrypted). You are responsible for complying with all applicable laws and policies. This project is not affiliated with or endorsed by the TAK Product Center.

## License

[MIT](LICENSE) © 2026 SECT0101.

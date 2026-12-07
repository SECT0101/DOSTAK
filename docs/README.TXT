DOS TAK 1.0.0 - a TAK client for DOS
====================================

Two programs, both on one floppy. No installer.

  DOSTAK.EXE    386 or better (CF-27 class laptops). VESA map with USGS
                topo / imagery / shaded relief, TAK Server over TLS 1.2
                with client certificates, mesh, packet radio, drawing,
                navigation, night mode. Falls back to a text screen if
                the video card has no suitable VESA mode (or use /TEXT).
  DOSTAK16.EXE  any PC from an 8088 up (640 KB). Text screen: contacts
                with range and bearing, chat, alerts, markers, GPS,
                mesh, plain-TCP TAK Server, packet radio, gateway.

DOS TAK talks to ATAK, WinTAK, iTAK, TAK98 and TAK Server: mesh SA on
239.2.3.1:6969, mesh chat on 224.10.10.1:17012, direct messages on TCP
4242, TAK Server streaming CoT (XML or TAK protocol). The packet radio
format is the same as TAK98, so DOS TAK and TAK98 hear each other.


WHAT YOU NEED
  - MS-DOS 5 or later (Windows 98: "Restart in MS-DOS mode", or a boot
    floppy). FreeDOS works too. DOSTAK16 runs on DOS 3.3 and later.
  - DOSTAK.EXE: a 386 with 4 MB of RAM or more. A math coprocessor is
    used when present. The DOS extender (CauseWay) is built in: no
    DOS4GW or CWSDPMI file is needed. HIMEM.SYS (and EMM386 if you use
    it) is fine.
  - For the map: a VESA video card with 800x600 (or 640x480) in 65,536
    colors. Most cards from 1996 on have it; old cards may need a VESA
    driver such as UNIVBE first.
  - A mouse driver (MOUSE.COM / CTMOUSE) if you want to click or use a
    touchscreen. Everything also works from the keyboard.
  - For the network: a DOS "packet driver" (see NETWORK below).


QUICK START
  1. Copy the files to a folder, for example C:\DOSTAK.
  2. Load your packet driver (example for an NE2000 card):
         NE2000 0x60 10 0x300
  3. Check WATTCP.CFG (DHCP is the default).
  4. Start DOSTAK (or DOSTAK16), press F2 and set your callsign, team,
     the TAK Server address and the GPS port. F2 settings are saved in
     DOSTAK.INI next to the program.
     Coming from TAKDOS (the old name)? DOS TAK reads TAKDOS.INI the
     first time and keeps your settings and device ID, then saves to
     DOSTAK.INI. Delete the old TAKDOS.EXE files and TAKDOS.INI after.

  DOSTAK /TEXT    text screen instead of the map (32-bit program)
  DOSTAK /50      50-line text screen on VGA
  DOSTAK /NONET   start without the network (GPS and radio only)


NETWORK
  DOS has no built-in networking. DOS TAK uses the Watt-32 TCP/IP stack,
  which needs a packet driver for your network card:

  - Ethernet card: use the packet driver from the card's driver disk or
    the free Crynwr collection (NE2000.COM, 3C509.COM, PCNTPK.COM, ...).
    PCMCIA cards need card services or a point enabler first. CardBus
    cards and Wi-Fi cards do not work under DOS.
  - Serial cable to a router or Raspberry Pi (SLIP): load a SLIP packet
    driver (ETHERSL, SLIPPER or CSLIPPER) on a COM port that the GPS
    and radio do not use, and set a fixed address in WATTCP.CFG. The Pi
    or router then gives DOS TAK its Wi-Fi or LTE link.
  - No network at all: packet radio and GPS still work.

  WATTCP.CFG is read from the program folder (or the current folder).
  To keep it elsewhere: SET WATTCP.CFG=C:\NET


THE MAP SCREEN (DOSTAK.EXE)
  Left buttons   + - zoom, FOLLOW keeps you centered, TRK UP turns the
                 map so your direction of travel is up (GPS moving),
                 NIGHT, RINGS (range rings), R & B (range and bearing:
                 tap two points), TRAIL, DRAW (line, area, box, circle;
                 tap points, then DONE), MARK (pick a type, tap the map),
                 GO TO (MGRS or lat/lon), 911 (alerts).
  Map            drag to pan. Right-click, or hold a finger still for a
                 second on a touchscreen, for: drop marker here,
                 navigate here, range and bearing from here, center
                 here, delete your marker or drawing, geofence on/off.
  Contacts       right side, nearest first, in two tabs: Contacts (TAK
                 users) and Map items (markers, feeds, everything else).
                 Click a tab or press Tab to switch. Click an entry to
                 select it, click again to center the map on it.
                 Columns: F2 > "Contact list columns" gives each
                 column a position (1, 2, 3...) or Hidden: Team,
                 Range, Brg, Age, Speed, Course, Grid, Via, Type.
                 Callsign always stays.
  Chat           type and press Enter. "To:" (or F3) picks everyone or
                 the selected contact. Ctrl+Up / Ctrl+Down scroll.
  Keys           arrows pan, PgUp / PgDn zoom, Home centers on you,
                 F1 help, F2 setup, F3 chat to, F4 mark, F5 go to,
                 F6 night, F7 radio, F8 navigate to the selected
                 contact, F9 alerts, F10 quit, F11 map menu,
                 F12 screenshot (SHOTnnn.BMP).
  Dark theme     F2 > Dark theme: dark grey screen with light text. Night
                 mode (F6) still turns everything red.


THE TEXT SCREEN (DOSTAK16.EXE, or DOSTAK /TEXT)
  Up / Down pick a contact, PgUp / PgDn scroll the chat. Tab switches
  the list between Contacts (TAK users) and Map items. Type and press
  Enter to send. F-keys as above (no F11 map menu); F2 also sets the
  list columns here. F12 saves the
  screen to SCREEN.TXT.


MAPS
  F11 > Map settings:
  - USGS over the Internet: The National Map tiles over HTTPS (needs a
    correct date: see TIME below).
  - My tile server: any URL with {layer} {z} {x} {y}, for example a tile
    cache on your own server; plain HTTP is faster on old hardware.
  - Offline: only tiles already on disk.
  Tiles are kept in TILES\ next to the program. F11 > Download this area
  saves the area on screen for offline use (zoom up to 16).
  Names on the map: F11 > Map settings > "Names on the map", or F11 >
  "Names on the map: change" to step through All, Auto (leaves out a name
  that would cover another one - handy when zoomed out) and Off (only the
  selected contact keeps its name).
  F11 > Import overlay loads KML, KMZ, data packages (.ZIP) and CoT
  files from the program folder or a MAPS\ folder.


TAK SERVER WITH TLS (DOSTAK.EXE)
  DOS TAK reads PEM files. Make them from your TAK .p12 files on any
  modern PC (usual password atakatak; with OpenSSL 3 add -legacy if
  asked):
    openssl pkcs12 -in truststore-root.p12 -nokeys -out CA.PEM
    openssl pkcs12 -in user.p12 -clcerts -nokeys -out CLIENT.PEM
    openssl pkcs12 -in user.p12 -nocerts -nodes -out CLIENT.KEY
  Copy them to the laptop (DOS file names: 8 letters, 3 for the type),
  then in F2 set Use TLS, the CA file and the client certificate and
  key. The key is stored without a password: give the laptop its own
  certificate that you can revoke.


SERVER CHANNELS (DOSTAK.EXE)
  F11 > Server channels lists the TAK Server channels (groups) your
  certificate is in; tick the ones you want and press F10. At least one
  must stay on. The status line shows how many are on (CH 3/5). Uses the
  server's HTTPS port (ApiPort in DOSTAK.INI, normally 8443) and needs
  channel selection on the server (x509useGroupCache).
  DOS TAK warns in chat when your client certificate expires within
  30 days.

ROUTING (DOSTAK.EXE)
  Road directions: right-click the map > "Road directions to here" (or
    near a contact: to that contact), or F11 > "Road directions to the
    selected contact". The route is drawn in blue; the arrow and the text
    at the bottom say what comes next ("In 0.3 mi: Turn left onto Main
    Street"), how far is left and about how long. F11 > Directions lists
    the turns. Off the route for 10 seconds while moving: DOS TAK finds a
    new one. Routing and downloads pause the screen for a moment.
  Maps for the trip: F11 > Download maps along the route saves the map
    tiles in a strip along the route (0.3 to 3 mi either side, the zoom
    levels you pick) for offline use. F11 > Download this area shows how
    far it has got and can stop it.
  Online: a routing server (OSRM); the default is the free public demo
    server router.project-osrm.org (light use, the odd "busy" answer).
  Offline: F11 > Download road data saves OpenStreetMap roads in ROADS\:
    all roads on the screen (zoom in to about 20 x 20 miles or less), or
    main roads (interstates, US and state highways) for a whole state or
    region, in 1-degree tiles. A whole state is quicker in TAK98 on a newer
    PC; copy its ROADS folder - TAK98 and DOS TAK use the same files.
    Road data comes from overpass.private.coffee; if it is down or busy
    DOS TAK tries overpass-api.de once. If both fail, try again later.
  F11 > Routing settings: Automatic (online, offline without Internet),
    Online only or Offline only, and the two servers.
  TAK routes: DRAW > Route - tap the waypoints, DONE, name it. It goes
    out as an ATAK route (b-m-r). Right-click any route or line > "Follow
    this route": straight legs from point to point, for off-road or on
    foot; the arrow points at the next point.
  DOSTAK16 has no routing (no map).

ALERTS AND SOUNDS
  F2 > Alerts and sounds: turn each alert's sound on or off and pick its
  tone (you hear it as you change it): new TAK user, chat message,
  emergency alert (with "repeat until acknowledged"), geofence. Map
  items never make the new-user sound. "Geofence alerts for" picks TAK
  users only, or users and map items. Sounds use the PC speaker.

TIME
  DOS keeps local time. Set "Local time minus UTC (min)" in F2, for
  example -360 for US Central standard time, -300 in summer. Wrong time
  shows up as markers that go stale at once and TLS certificate errors.
  With a GPS, turn on "Set PC clock from GPS".


GPS AND PACKET RADIO
  GPS: NMEA 0183 (RMC, GGA, VTG) on COM1-COM4, usually 4800 baud.
  Radio (F7): a KISS TNC on another COM port. Amateur mode puts your
  callsign on every frame and sends nothing encrypted. Compact format
  is short TAK98/DOS TAK messages; full CoT XML is readable by any
  CoT-aware station but several times longer on the air.


FILES
  DOSTAK.INI    settings          MARKERS.TXT  your markers
  SHAPES.TXT    your drawings     TILES\       map cache
  LOGS\         DOSTAK.LOG (diagnostics), COTyymmdd.LOG (CoT log, F2)


NOT IN 1.0.0 (TAK98 has them)
  Data package browse / send / receive, iconsets, a scanned map image,
  getting a certificate from the server (enrollment), WAV sounds.
  DOSTAK16 has no routing.
  DOSTAK16 has no map, no TLS and no KML import, and keeps 40 contacts.


TROUBLESHOOTING
  "No PKTDRVR found"   load your packet driver before DOS TAK.
  Text screen only     no VESA 800x600 or 640x480 in 65,536 colors.
  Server "connection refused / timed out"   check host, port, TLS.
  TLS "certificate expired"   check the date and the UTC offset.
  Map stays gray       see the status bar; check the Internet link or
                       use your own tile server / offline tiles.


LICENSES
  DOS TAK is MIT licensed. It includes Watt-32 (Erick Engelke, Gisle
  Vanem and others), BearSSL (Thomas Pornin, MIT), stb_image (public
  domain / MIT), the Open Watcom C runtime with the CauseWay DOS extender,
  and root certificates from the Mozilla CA list (MPL 2.0, in the 32-bit
  program). See the LICENSES folder. Map data: U.S. Geological Survey,
  The National Map (public domain). Road data and directions:
  (c) OpenStreetMap contributors, ODbL (openstreetmap.org/copyright);
  routes from OSRM (project-osrm.org).

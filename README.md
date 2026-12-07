# clubhouse_www

A demonstration of a small webserver and website on a simple embedded device

![website](./web.png)

An ESP-01 (ESP8266) web server with a React + TypeScript UI. The uptime and
free heap are pushed to the browser over a WebSocket once a second.

## How the build works

`gen_content.py` runs before every build. For the device and the PlatformIO PC
builds, it runs as a PlatformIO pre-build script. For CMake builds, a custom
target runs it. Each step is skipped when its output is already newer than its
inputs.

1. **htcw_buffers (C)**: `include/interface.h` → `src/interface_buffers.c`,
   `src/buffers.c`, `include/interface_buffers.h`, `include/buffers.h`
2. **htcw_buffers (JS)**: `include/interface.h` → `www/src/gen/*.js`
3. **Vite**: runs `npm ci`/`npm install` the first time, then `npm run build` → `www/dist/`
4. **clasptree**: `www/dist/` → `include/httpd_content.h` (compressed, in PROGMEM)
5. **clasptree** again: `www_portal/` → `include/portal_content.h`, the Wi-Fi setup
   portal. It uses the `portal_` prefix, so its handlers and routing table are
   separate from the main site's.

All of these are generated, so they're git-ignored. You need **Node.js** on
PATH (restart VS Code after you install it).

You can run the whole pipeline without building firmware:

```
python gen_content.py
```

## Wi-Fi setup

At boot the device tries, in order:

* **With a 128x64 display:** the networks saved by the setup portal, then the
  build-time network

![website](./config.png)

* **Headless, or with a 128x32 display:** the build-time network, then the ones
  saved by the portal. (A QR code only fits 32 rows at 1 pixel per module, which
  is too small to scan reliably, so the 128x32 portal is text only.)

The portal remembers the last 5 networks saved with it (`NET_SAVED_MAX`, 1 to 5).
With more than one saved, the device scans first and tries the saved networks it
can see, strongest signal first. Then it tries the newest saved network the scan
didn't see (a scan never shows a hidden network, and can miss one now and then);
`WIFI_TRY_UNSEEN` sets how many of those to try (default 1). Saving a network
that's already in the list replaces its password and makes it the newest; saving
a 6th drops the oldest.

The build-time network is optional: copy `wifi.ini.example` to `wifi.ini` and
fill in your SSID and password. Without `wifi.ini` the setup portal is the only
way to configure the device.

If none of them connects within 20 seconds (`WIFI_CONNECT_TIMEOUT_MS`), or there
are none, it starts the **setup portal**:

1. The device scans for networks, then starts its own access point, named
   `ESP-` plus 4 hex digits of the chip ID.
2. The display shows a QR code for joining that network, with the name and
   password beside it. The password is random each time. Point a phone's camera
   at the code to join. (On a 128x32 display: the name, password and address as text.)
3. Once a phone has joined, the QR code changes to the portal's address,
   `http://4.3.2.1/`. Most phones open the page by themselves, because the
   device answers every DNS lookup with its own address. (Lookups for other
   record types, such as IPv6 addresses, get "no records" rather than "no such
   name", which some phones would take to mean the name doesn't exist at all.)
   If the page doesn't open, scan the QR code.

   The address isn't a private one like `192.168.4.1` on purpose: Samsung phones
   (and other Android phones with the same option turned on) skip their
   captive portal check when its hostname resolves to a private address, so the
   page would never pop up. The setup network has no internet, so borrowing a
   public address does no harm. Build with `-DNET_AP_IP=192,168,4,1` to change it.
4. Pick your network, type the password and save. The device adds them to its
   list of saved networks in the ESP8266's own Wi-Fi config area in flash,
   restarts, and joins your network.

If there were saved credentials that didn't work (for example, the router was
off), the portal restarts the device after 5 minutes with nobody joined, to try
again (`PORTAL_RETRY_MS`). With no credentials at all, it waits until it's set up.

Headless, nobody can read a random password, so the portal's access point is
open. To use a fixed password instead, add `-DPORTAL_AP_PASS=\"your-password\"`
(8 to 63 characters) to `build_flags`.

### Starting over

The portal's saved credentials survive firmware uploads. To clear them, erase
the whole flash, then upload again (the erase removes the firmware too):

```
pio run -e esp01_1m -t erase
pio run -e esp01_1m -t upload
```

Credentials from `wifi.ini` are compiled into the firmware, so erasing doesn't
remove them. To test the portal, rename `wifi.ini` (to `wifi.ini.off`, say),
then build and upload again.

The serial log shows where the credentials it tries came from:

```
Connecting to "YourNetwork" (build)    from wifi.ini
Connecting to "YourNetwork" (saved, in range)            from the portal, seen in the scan
Connecting to "YourNetwork" (saved, not seen in scan)    from the portal, tried anyway
Connecting to "YourNetwork" (saved)                      the only one saved (no scan)
```

Before that, it lists the saved networks (never the passwords), and the raw
contents of the SDK's AP cache, which is where they're kept.

To test with only one network around, build with
`-DNET_SCAN_IGNORE=\"YourNetwork\"`: scans then act as if that network were out
of range (it's also left off the portal's list). Uploading firmware doesn't
touch the saved networks, so you can switch between builds with and without it.

With nothing to try, it logs `No Wi-Fi credentials: starting the setup portal`.
To test the "saved network doesn't work" case instead, switch off the network or
change its password: the portal starts after the connection timeout.

### Flash layout

The firmware uses `eagle.flash.1m.ld`, which has no filesystem partition, so
the space goes to the program (and the embedded website). Nothing here uses a
filesystem: the portal's credentials are kept by the Wi-Fi SDK itself, in its
AP cache (`wifi_station_ap_number_set()` / `wifi_station_get_ap_info()`), which
holds up to 5 networks in the same config sectors as before.

## Live data

* `GET /ws` upgrades to a WebSocket. When a client connects, the device sends
  one binary frame right away, then one each time the uptime second changes.
* Each frame is a `web_status_t` (see `include/interface.h`) serialized
  big-endian by htcw_buffers: `uint32 uptime_seconds, uint32 free_bytes,
  uint8 ws_clients` (the number of open WebSockets, shown on the page and the display).
  The browser decodes it with the generated `webStatusRead()`.
* Up to `WS_MAX_CLIENTS` (default 4) sockets can be open at once. Ping, close
  and protocol errors are handled. A client that stops reading is dropped
  instead of blocking `loop()`.
* To add a field, edit `interface.h` and rebuild. The C and JS serializers are
  regenerated together, so the two ends always agree.

## Display

You can attach an I2C based 128x64 or 128x32 SSD1306 display to the device.

GPIO: SDA is 0, SCL is 2

It will display the address, the uptime, the free heap, and the number of open
WebSocket connections once connected.
While the setup portal runs, it shows the portal's QR codes instead (see Wi-Fi setup).
Without a display, the device runs headless.

If using a 128x32 display define `SSD1306_HALF`

You can save some flash and RAM if running headless by defining `SSD1306_NONE`, otherwise a screen will be used if present

To save power, the display is only sent what changed: each status line
remembers what it shows, only the characters that differ are redrawn, and only
the columns and pages that cover them go over I2C (usually one digit of the
uptime, 16 to 32 bytes instead of the whole 512 to 1024 byte frame). Nothing is
sent when nothing changed.

Power-related build flags:
* `SSD1306_CONTRAST` (default `0x7F`): panel brightness. An OLED draws less
  current at lower brightness, so try `0x20`-`0x40` on battery.
* `UI_I2C_CLOCK` (default `400000`): the display's I2C clock. Use `100000` if long
  wires give you trouble.
* `LOOP_IDLE_MS` (default `5`): how long `loop()` pauses when it had nothing to
  do. `0` turns it off.
* `PORTAL_IDLE_MS` (default `5`): the same pause while the setup portal runs.
  It's kept short even with `POWER_SAVE`, so a phone that just joined gets its
  DNS answers quickly and its sign-in page pops up.

The Wi-Fi radio stays in modem sleep (it naps between the router's beacons).
Deep sleep isn't used, because it drop web requests and WebSockets.
Light sleep is used if `POWER_SAVE` is defined. Also when that is defined `LOOP_IDLE_MS` defaults to 100 instead of 5 to allow light sleep to happen.

## UI development on a PC

```
cd www
npm install
DEVICE=192.168.1.50 npm run dev     # default target is esp01.local
```

The Vite dev server proxies `/ws` to the device, so you get hot reload against
live data. (On Windows cmd: `set DEVICE=192.168.1.50 && npm run dev`.)

## Running on your PC (no hardware needed)

The real `src/main.cpp` can run as a normal Windows, Linux or macOS program. It
serves the React UI and `/ws` at http://127.0.0.1:8080/. There's also a unit
test program for the WebSocket code and the generated serializer. No WSL,
MSYS2 or ESP-01 is needed.

You need **Python 3** and **Node.js** on PATH either way. Each build runs
`gen_content.py` first.

### With CMake (Visual Studio / MSVC, or any compiler)

In Visual Studio, use **File → Open → Folder…** on the project folder. It picks
up `CMakeLists.txt`. Choose `clubhouse_host.exe` as the startup item and
press F5.

Or from a Developer Command Prompt:

```
cmake -B build
cmake --build build --config Release
build\Release\clubhouse_host.exe
ctest --test-dir build -C Release          (runs ws_test)
```

| Target | What it is |
|---|---|
| `clubhouse_host` | The firmware, running on your PC |
| `ws_test` | Unit tests; prints `all ws_proto tests passed` |

The same `CMakeLists.txt` also works with MinGW-w64, GCC and Clang. Single-config
generators such as Ninja or Makefiles put the programs directly in `build/`.

### With PlatformIO (needs GCC on PATH)

`platformio.ini` has two PC environments too:

| Command | What it does |
|---|---|
| `pio run -e native -t exec` | Runs the firmware on your PC |
| `pio run -e native_test -t exec` | Runs the unit tests |

PlatformIO's `native` platform doesn't ship a compiler. It uses whatever GCC is
on PATH, for example [WinLibs](https://winlibs.com) MinGW-w64 on Windows. In VS
Code you can also pick the env in the PlatformIO sidebar and click **Upload**.
On `native`, Upload just runs the program.

### Options

Environment variables for the PC program:
* `PORT`: the port to listen on (default 8080; the `80` in `main.cpp` is ignored on the PC)
* `BIND`: the address to listen on (default `127.0.0.1`). Use `0.0.0.0` to open it
  from your phone on the same network. Windows Firewall will ask the first time.
* `PORTAL`: set to `1` to make the Wi-Fi connection "fail", so the setup portal
  runs instead of the main site. The QR codes are printed in the console (they
  scan from the screen). After 10 seconds the program acts as if a phone joined
  and switches to the portal URL. Saving prints the credentials and exits, the
  way the device restarts.

```
set PORT=9000 && build\Release\clubhouse_host.exe        (cmd)
$env:PORT=9000; .\build\Release\clubhouse_host.exe      (PowerShell)
```

On the PC, the free heap is a fixed fake value (41234 bytes) so it's easy to
check it round-trips. Uptime is real. To test how the page handles a lost
connection, stop the program with Ctrl+C and start it again. The page should
show **Offline** within 3 seconds, then go back to **Live** when you restart
the program.

### How it works

`test/host/shim/` has small stand-ins for the parts of the Arduino core that
`main.cpp` uses:

* `Arduino.h`: `millis`, `micros64`, `delay`, `Serial`, `ESP.getFreeHeap`, `PROGMEM`, `pgm_read_byte`/`pgm_read_word`
* `ESP8266WiFi.h`: `WiFiClient`/`WiFiServer` over Winsock2 or BSD sockets
* `ESP8266mDNS.h`, `Wire.h`: no-ops
* `bearssl/bearssl_hash.h`: maps BearSSL's SHA-1 onto `test/host/sha1.c`
* `host_main.cpp`: `main()`, which starts Winsock, then calls `setup()` and loops `loop()`

`host_platform.h` holds all the platform and compiler differences, using the
preprocessor only:
* `_WIN32`: Winsock2 instead of BSD sockets
* `_MSC_VER`: `strncasecmp` maps to `_strnicmp`, and `HOST_PRINTF_FMT()` expands to nothing

There is one more `#ifdef` for MSVC: `test/host/sha1.c` defines `BYTE_ORDER`.

`src/net.cpp` and `src/ui.cpp` each have an `#ifdef ESP8266` section and a PC
section, for Wi-Fi and the display.

Linking:
* Windows needs `ws2_32`. CMake adds it, and for PlatformIO
  `test/host/native_env.py` does.
* MinGW builds are linked `-static`, so the `.exe` runs without MinGW's DLLs.
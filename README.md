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

All of these are generated, so they're git-ignored. You need **Node.js** on
PATH (restart VS Code after you install it).

You can run the whole pipeline without building firmware:

```
python gen_content.py
```

## Setup

Copy `wifi.ini.example` to `wifi.ini` and fill in your SSID and password.

## Live data

* `GET /ws` upgrades to a WebSocket. When a client connects, the device sends
  one binary frame right away, then one each time the uptime second changes.
* Each frame is a `web_status_t` (see `include/interface.h`) serialized
  big-endian by htcw_buffers: `uint32 uptime_seconds, uint32 free_bytes`.
  The browser decodes it with the generated `webStatusRead()`.
* Up to `WS_MAX_CLIENTS` (default 4) sockets can be open at once. Ping, close
  and protocol errors are handled. A client that stops reading is dropped
  instead of blocking `loop()`.
* To add a field, edit `interface.h` and rebuild. The C and JS serializers are
  regenerated together, so the two ends always agree.

## Display

You can attach an I2C based 128x64 or 128x32 SSD1306 display to the device.

GPIO: SDA is 0, SCL is 2

It will display the address, the uptime, and the free heap once connected.

If using a 128x32 display define SSD1306_HALF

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

* `Arduino.h`: `millis`, `micros64`, `delay`, `Serial`, `ESP.getFreeHeap`, `PROGMEM`
* `ESP8266WiFi.h`: `WiFiClient`/`WiFiServer` over Winsock2 or BSD sockets
* `ESP8266mDNS.h`, `Wire.h`: no-ops
* `bearssl/bearssl_hash.h`: maps BearSSL's SHA-1 onto `test/host/sha1.c`
* `host_main.cpp`: `main()`, which starts Winsock, then calls `setup()` and loops `loop()`

`host_platform.h` holds all the platform and compiler differences, using the
preprocessor only:
* `_WIN32`: Winsock2 instead of BSD sockets
* `_MSC_VER`: `strncasecmp` maps to `_strnicmp`, and `HOST_PRINTF_FMT()` expands to nothing

There are two more `#ifdef`s, both for MSVC:
* `src/main.cpp`: a `MAYBE_UNUSED` macro, so the ESP8266 build is unchanged
* `test/host/sha1.c`: defines `BYTE_ORDER`

Linking:
* Windows needs `ws2_32`. CMake adds it, and for PlatformIO
  `test/host/native_env.py` does.
* MinGW builds are linked `-static`, so the `.exe` runs without MinGW's DLLs.


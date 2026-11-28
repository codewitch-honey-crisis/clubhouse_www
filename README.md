# clubhouse_www

An ESP-01 (ESP8266) web server with a React + TypeScript UI. The uptime and
free heap are pushed to the browser over a WebSocket once a second.

## How the build works

`gen_content.py` runs as a PlatformIO pre-build script. Each step is skipped
when its output is already newer than its inputs.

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

## UI development on a PC

```
cd www
npm install
DEVICE=192.168.1.50 npm run dev     # default target is esp01.local
```

The Vite dev server proxies `/ws` to the device, so you get hot reload against
live data. (On Windows cmd: `set DEVICE=192.168.1.50 && npm run dev`.)

## Host tests (no hardware needed)

`test/host/` has unit tests for the WebSocket protocol code and a small
POSIX stand-in for the Arduino/ESP8266WiFi APIs, so the real `main.cpp` can be
run as a Linux/macOS/WSL program:

```
python gen_content.py
gcc -Iinclude -Itest/host test/host/ws_test.c src/ws_proto.c src/interface_buffers.c src/buffers.c test/host/sha1.c -o test/host/ws_test && test/host/ws_test

g++ -std=gnu++17 -DWIFI_SSID='"x"' -DWIFI_PASS='"y"' -Itest/host/shim -Iinclude -Itest/host \
  -x c src/ws_proto.c src/interface_buffers.c src/buffers.c test/host/sha1.c \
  -x c++ src/main.cpp test/host/shim/host_main.cpp -o fw_host
PORT=8080 ./fw_host      # then open http://127.0.0.1:8080/
```

`sha1.c` is only used by these host tests. On the device, SHA-1 comes from
the core's BearSSL. The ESP8266 SDK's `libcrypto.a` already exports
`SHA1Init`/`SHA1Update`/`SHA1Final`, so a second copy in `src/` would collide
at link time.

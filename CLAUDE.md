# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

HotYet is a solar-powered boiler thermometer built from two Seeed XIAO ESP32-C5 boards (Arduino framework, PlatformIO). See `README.md` for user setup steps and wiring.

## Commands

One PlatformIO project holds three programs, each an environment in `platformio.ini`: `bench` (default; probe test over USB), `roof` (sensor) and `home` (receiver).

```sh
pio run -e bench -e roof -e home        # build all three; plain `pio run` builds only bench
pio run -e home -t upload               # flash one unit
pio run -e bench -t upload -t monitor   # flash, then serial monitor (115200)
pio run -e home -t erase                # wipe flash, including saved Wi-Fi and pairing
```

If `pio` is not on PATH, on Windows it is at `%USERPROFILE%\.platformio\penv\Scripts\pio.exe`.

There are no tests or linter. Building all three environments is the automated check; behavior has to be verified on hardware.

The roof unit deep-sleeps, so its USB port disappears between readings. It stays awake for at least 15 s after a reset. If an upload still fails, hold B, tap R, release B, and upload again.

## Architecture

Each environment compiles only its own `src/<name>/` directory (`build_src_filter`). Shared headers are in `include/`; `bench` also includes the probe driver from `src/roof/ds18b20.h`. The driver is custom because the common OneWire library does not build on the ESP32-C5.

### Radio protocol (`include/message.h`)

The units talk over ESP-NOW, not through the router:

- Roof wakes, sends `BoilerMessage`, and waits about 200 ms for a `ReplyMessage` carrying the sleep interval. The home unit's settings therefore reach the roof only at its next wake-up.
- To pair, the roof broadcasts `HelloMessage` on channels 1–13. The home unit answers only if it has no paired roof or its pairing window is open, or the sender is already its roof.
- The home unit sits on the router's channel, so the roof remembers the last channel that worked (RTC memory) and rescans when sending fails.

Receivers tell messages apart by length and then magic number. When changing a message layout, change its magic, update both programs and reflash both units. The home receive callback and its `Incoming` buffer assume `BoilerMessage` is the largest message the home unit accepts.

### Home unit modes (`src/home/main.cpp`)

It boots into one of two modes, which register different web routes:

- **Setup** (no saved Wi-Fi, or joining it failed): access point with a fresh password, captive-portal DNS and the Wi-Fi form. ESP-NOW is not started. With saved credentials it restarts after 3 idle minutes to retry, which covers a router that is slow after a power cut.
- **Normal**: joins Wi-Fi, starts ESP-NOW, serves `http://hotyet.local`.

The receive callback only queues packets; `loop()` handles them and sends the reply, so anything that blocks `loop()` can make the roof miss it.

Settings persist through `Preferences`, in namespace `home` on the home unit and `roof` on the roof unit. HTML is built from strings, with the shared wrapper in `src/home/page.h`.

## Constraints

- No personal data (Wi-Fi names, passwords, MAC addresses) in the code. It is entered on the setup page and stays in the device's flash, unencrypted.
- 2.4 GHz only: both programs switch the 5 GHz radio off, and the roof unit must never transmit on 5 GHz outdoors.
- Never present an old or failed reading as current. For any future heater control (Google Home is the planned next phase), an old or missing reading must never turn a heater on.
- The roof unit runs on a small battery: keep awake time short, write flash only when a value changes, and keep the low-battery cutoff (`BATTERY_LOW_MV`) ahead of any radio use.
- Scanned network names are untrusted: pass them through `escapeHtml`. Every POST handler must check `goodToken()` first.
- The platform is pinned in `platformio.ini` so that a new release cannot change the build.

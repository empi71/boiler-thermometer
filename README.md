# HotYet

A solar-powered boiler thermometer: is the water hot yet?

1. In VS Code, install the **PlatformIO IDE** extension and open this folder.
2. Breadboard test first: run `bench > Upload and Monitor`. It should print the temperature every 2 seconds.
3. Upload `home` to the home unit. **Attach its antenna first.**
4. On your phone, join the **HotYet** Wi-Fi with the password on the unit's screen. The setup page should open by itself; if not, open `http://192.168.4.1`.
5. Pick your Wi-Fi, type its password, choose how often to measure, and save.
6. Upload `roof` to the roof unit, antenna attached. The two units pair by themselves.
7. Back on your home Wi-Fi, open `http://hotyet.local`.

Nothing personal is in this code. Wi-Fi details stay in the home unit's own memory, unencrypted, so erase it before giving it away (`pio run -e home -t erase`).

- **Change the interval or pair another roof unit:** `http://hotyet.local/settings`
- **Change Wi-Fi:** the same page, or hold Boot on the home unit for 5 seconds
- **No screen connected?** The setup password is also printed in the serial monitor.

The roof unit sleeps, so its USB port disappears between readings. It stays awake for at least 15 s after a reset.
If an upload still fails, hold **B**, tap **R**, release **B**, and upload again.

Both units use 2.4 GHz only. The 5 GHz radio is switched off in the code.

## Screen wiring (home unit, and the breadboard test)

| Screen | XIAO ESP32-C5 |
|---|---|
| GND | GND |
| VDD | 3V3 |
| SCK | D5 |
| SDA | D4 |

## Roof wiring (XIAO ESP32-C5)

| From | To |
|---|---|
| Probe red | D0 |
| Probe yellow | D1 |
| Probe black | GND |
| 4.7 kΩ resistor | between D0 and D1 |
| Solar panel + | KSD9700 thermal switch (40 °C, normally closed, taped to the battery), then HW-736 solar input + |
| Solar panel - | HW-736 solar input - |
| Battery | HW-736 battery socket |
| HW-736 system/load output + / - | XIAO BAT+ / BAT- pads (underside) |

The HW-736 output must read 4.2 V or less before you connect it to the BAT pads. If yours gives 5 V, do not connect it to those pads.

Check every polarity with a multimeter first. Red and black on small battery plugs are not standardised.
Unplug the battery from the HW-736 before connecting USB to the XIAO: both boards contain a charger.

Never cut or strip the battery's own wires. If the HW-736 has one battery socket, use a ready-made Y-lead.

For Google Home later: never let an old or missing reading turn a heater on. Keep the boiler's own thermostat and safety cutout.

## Enclosure

3D-printable parts are in `enclosure/`:

| File | Part |
|---|---|
| `home-case-body.stl` | home unit: case body |
| `home-case-front.stl` | home unit: front, with the screen window |
| `roof-hood.stl` | roof unit: hood |

The pictures show the assembled design: the home unit [from the front](enclosure/home-one-piece-front.png) and [open](enclosure/home-one-piece-open.png), and the roof unit [from the front](enclosure/roof-one-piece-front.png) and [from the back](enclosure/roof-one-piece-back.png).

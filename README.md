# Boiler thermometer

1. In VS Code, install the **PlatformIO IDE** extension and open this folder.
2. Breadboard test first: run `bench > Upload and Monitor`. It should print the temperature every 2 seconds.
3. In `include/config.h`, set your Wi-Fi name and password.
4. Plug in the home unit and run `home > Upload`, then `Monitor`. Copy the `HOME_MAC` line it prints into `config.h`.
5. Plug in the roof unit and run `roof > Upload`. **Attach its antenna first.**
6. Open `http://boiler.local` on your phone or computer.

`MEASURE_EVERY_MINUTES` in `config.h` sets the interval. Re-flash both units after changing it.

The roof unit sleeps, so its USB port disappears between readings. It stays awake for 15 s after a reset.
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

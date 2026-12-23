# esp32tocrt — 1986 Broadcast Test Card ("HELLO CRT!") on VHF Channel 4

[![Watch the Demo on YouTube](https://img.youtube.com/vi/xZnRXhZnhZE/maxresdefault.jpg)](https://www.youtube.com/watch?v=xZnRXhZnhZE)

🎬 **Demo Video:** <https://www.youtube.com/watch?v=xZnRXhZnhZE>

Broadcast a live 16-shade grayscale 1986 monochrome TV test card, ticking `ON AIR` clock, bouncing `"HELLO CRT!"` badge, and authentic +4.5 MHz FM sound straight from a classic **ESP32** (`ESP32-D0WD-V3`) to a vintage RF-only **CRT television** (built for a **1986 MultiTech MB-1200** 12" B&W CRT) using **only two short insulated jumper wires and zero extra parts**.

*RF carrier synthesis adapted from [`itskevinb/rabbit-ears`](https://github.com/itskevinb/rabbit-ears) (MIT).*

---

## ⚠️ Safety First (Vintage CRT Hot Chassis Warning)

Many vintage portable CRT televisions use a **hot chassis** where mains AC can be tied to internal metal or near the external antenna terminals.
- **Air-couple only:** Tape or hold the **insulated** ends of the two jumper wires **2–10 mm away** from the TV's `VHF` 300Ω antenna screws or whip antenna lead.
- **Never** make direct bare-metal contact between the ESP32 wires/ground and the TV screws, and never open the CRT enclosure.

---

## Hardware & Wiring

[View the ESP32 kit on Amazon](https://link.amazon/B0g3XJhkj) **(paid affiliate link)**

As an Amazon Associate I earn from qualifying purchases.

- **Board:** Classic 30-pin **ESP32-WROOM-32** (`ESP32-D0WD-V3`, dual-core 240 MHz with APLL — newer S2/S3/C3 variants do not have the 27 MHz APLL used here)
- **Pin `D4` (GPIO 4):** Picture carrier (`I2S0` @ 27 Mbit/s APLL → 13.5 MHz pulse train → 5th harmonic at **67.50 MHz** = VHF Channel 4 video)
- **Pin `D5` (GPIO 5):** Sound carrier (`I2S1` @ 27 Mbit/s APLL → 9.0 MHz pulse train → 8th harmonic at **72.00 MHz** = +4.50 MHz NTSC intercarrier FM audio)

Leave the far ends of both jumper wires unconnected (open stub antennas) positioned a few millimeters from the TV's `VHF` screws, and tune the TV to **VHF Channel 4**.

---

## 4 Broadcast Modes

Press the onboard **`BOOT`** button (`GPIO 0`) or send `1`–`4` over USB Serial (`115200` baud):

1. **Mode 1 (`FM: CHIME`):** 1986 Circular `"MULTITECH"` Test Card + ticking `ON AIR` clock + bouncing `"HELLO CRT!"` + 3-note broadcast chime (`C5–E5–G5`) every 3 seconds
2. **Mode 2 (`FM: 440HZ`):** 1986 Circular Test Card + steady 440 Hz tuning tone
3. **Mode 3 (`FM: QUIET`):** 1986 Circular Test Card + silent FM carrier (quiets TV static)
4. **Mode 4 (`FM: BOOP!`):** Full-screen 8-step broadcast grayscale bars + big bouncing `"HELLO CRT!"` logo with arcade wall-bounce boops (high `C6` on corner hit!)

You can also adjust peak white carrier floor live over serial with `w24`..`w96` (default `w48`).

---

## Build & Flash (PlatformIO)

```bash
pio run -t upload
pio device monitor -b 115200
```

*(Update `upload_port` / `monitor_port` in [`platformio.ini`](platformio.ini) if your ESP32 enumerates on a port other than `COM9`.)*

---

## Project Layout

- [`platformio.ini`](platformio.ini) — PlatformIO configuration for classic `esp32dev` (`-O2`)
- [`src/main.cpp`](src/main.cpp) — Dual-core VHF Channel 4 video + FM audio transmitter & 30 fps double-buffered renderer
- [`AGY/agy.md`](AGY/agy.md) — Full Antigravity design & build conversation log

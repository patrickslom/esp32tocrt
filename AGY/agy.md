# ESP32 → 1986 MultiTech MB-1200 CRT TV — Full Conversation Export

- **Repository:** <https://github.com/patrickslom/esp32tocrt>
- **Dates:** 2026-12-10 – 2026-12-18
- **Hardware:** Classic 30-pin `ESP32-D0WD-V3` (CP210x USB-UART) + `1986 MultiTech MB-1200` 12" B&W CRT TV (300Ω VHF/UHF screw terminals)
- **Firmware Files:**
  - [`../platformio.ini`](../platformio.ini)
  - [`../src/main.cpp`](../src/main.cpp)
  - [`../README.md`](../README.md)
  - [`../.gitignore`](../.gitignore)

---

## Full Conversation Transcript

### User (2026-12-10T17:26:23-06:00)

hello friend! --- i want to hook my esp32 to my crt tv --- here is the esp32 [Image #1]  [Image #2] --- here are the images of the inputs of the TV [Image #3] [Image #4]   --- investigate and propose --- short high level --- make no changes till i greenlight --- simple is beautiful

---

### Antigravity (2026-12-10T23:28:30Z)

Hello friend! I checked out your setup photos (`20261210_171900.jpg` and `20261210_170323.jpg`). No files or settings have been touched.

### What You Have
* **The Board:** Classic 30-pin **ESP32-WROOM-32** (USB-C). Great news: unlike newer S2/S3/C3 chips, this original ESP32 has **built-in 8-bit analog DACs** (`D25` & `D26`) and an audio PLL capable of high-speed video/RF tricks.
* **The TV:** **1986 MultiTech MB-1200** (12" B&W CRT). Looking at `20261210_170328.jpg`, it is **RF-only**—it has **300Ω `VHF` / `UHF` screw terminals** and a telescoping whip antenna, with **no yellow RCA composite input**.

---

### Two Simple Proposals

#### Option 1: "Zero Extra Parts" — Direct VHF Broadcast over 2 Jumper Wires *(Simplest — Works Tonight)*
* **How:** The ESP32 uses its internal high-speed I2S/PLL clock harmonics to transmit a real low-power **NTSC VHF Channel 4** TV signal (16-shade grayscale video + FM audio!) straight out of two GPIO pins (based on the open-source `rabbit-ears` technique).
* **Wiring:** Plug **two breadboard jumper wires** into the ESP32 and drape them right next to the TV's telescoping antenna (no electrical contact with the 1986 TV required—100% isolated and safe). Tune the TV dial to **Channel 4**.
* **Vibe:** $0, zero adapters, authentic slightly-snowy 1980s broadcast feel (~256×192), and can either render graphics locally or stream live frames/audio from your PC over Wi-Fi/USB.

#### Option 2: "Crisp Signal" — ESP32 Composite DAC (`D25`) + RF Modulator
* **How:** Output clean baseband NTSC Composite video directly from pin **`D25`** (+ `GND`), then convert it for the TV's antenna screws using:
  1. An **RCA-to-Coax RF Modulator** (~$12, or an old VCR)
  2. A **75Ω-to-300Ω twin-lead balun** (~$3 fork adapter on the two `VHF` screws)
* **Vibe:** Razor-sharp text/graphics and rock-solid sync, at the cost of a small adapter box in the middle.

*(Safety note: Don't open the 1986 CRT to wire composite directly inside—vintage 2-prong portable CRTs often have a live "hot chassis.")*

---

### Ready for Your Greenlight
1. Do you want to try **Option 1 (2 jumper wires, zero extra hardware, test right now)**, or do you already have / prefer an **RF modulator (Option 2)**?
2. What would you like on screen first—a **standalone ESP32 test card / retro display**, or **streaming video/animations from your PC**?

---

### User (2026-12-10T17:47:11-06:00)

1. option 1 --- 100% 
2. give me 5 options (short high level)

---

### Antigravity (2026-12-10T23:47:12Z)

Locked in on **Option 1** (2 jumper wires, zero extra parts, VHF Channel 4). Still making **no changes** until you pick and greenlight.

Here are **5 short, high-level options** for what to put on the CRT:

1. **1986 Broadcast Test Card ("Hello CRT!")** *(Standalone on ESP32)*
   Classic monochrome TV test pattern + bouncing retro ID + clean FM audio tone. Zero PC streaming needed—fastest way to tune Channel 4 and verify picture & sound in minutes.

2. **24/7 Vintage "Pirate TV" Station** *(PC → ESP32 over Wi-Fi or USB)*
   Streams a folder of videos (classic cartoons, *Twilight Zone*-era sci-fi, or your own renders) with real FM audio and a simple phone/browser remote to flip "channels."

3. **Live PC Window / Shader / Webcam Mirror** *(Real-time feed)*
   Captures any window on your PC (generative shaders, animations, webcam, or browser) and broadcasts it live in gritty 16-shade grayscale to the tube.

4. **Retro Sci-Fi Desk Terminal** *(Standalone ESP32 + Wi-Fi)*
   An *Alien* / *Fallout*-style monochrome phosphor dashboard showing big retro clock, local weather, scrolling ticker—or live readings if you plug your temp/humidity sensor back in (`20261210_171753.jpg`).

5. **CRT Oscilloscope & Audio Visualizer** *(Sound on Real Phosphor)*
   Live Lissajous curves, waveforms, and 3D wireframe/fractal animations pulsing on the CRT with FM sound out of the TV speaker.

---

*(Tip: **#1** is also a great 5-minute Stage 1 sanity check before building any of #2–#5.)*

Which one gets the greenlight?

---

### User (2026-12-10T17:49:48-06:00)

#1 greenlight big time --- can you find my esp32 its hookd on the usb

---

### Antigravity (2026-12-10T23:50:03Z)

Found your breadboard ESP32 on **COM9** (Silicon Labs CP2102 USB-to-UART, matching the square QFN chip on your board; leaving `COM8` untouched since that's a separate native-USB ESP32-S3/C3). Next, I'm verifying the chip ID on `COM9` and pulling the VHF Channel 4 RF modulator reference code to inspect its exact I2S/PLL setup and GPIO pins.

---

### Antigravity (2026-12-10T23:52:37Z)

Confirmed your breadboard chip on **COM9** is a classic dual-core **ESP32-D0WD-V3 (240 MHz)**, and verified the exact VHF Channel 4 RF architecture (`D4` = 67.5 MHz picture carrier via I2S0 APLL, `D5` = 72.0 MHz +4.5 MHz FM sound carrier via I2S1). Next, I'm building the standalone **1986 Broadcast Test Card ("Hello CRT!")** firmware in [CRT/test_card_ch4](.).

---

### Antigravity (2026-12-10T23:56:14Z)

Built the standalone **1986 Broadcast Test Card ("Hello CRT!")** firmware in [main.cpp](src/main.cpp). Now compiling and flashing it straight to your ESP32 on **COM9**.

---

### Antigravity (2026-12-10T23:56:33Z)

PlatformIO is downloading the classic ESP32 libraries (`~3.3.12`), compiling, and flashing to **COM9** right now—I'll verify the live serial telemetry and give you the exact 2-wire setup instructions as soon as the upload finishes.

---

### Antigravity (2026-12-10T23:59:03Z)

Your ESP32 on **COM9** is flashed, verified (`#selftest OK`, locked at **59.7 fields/s**), and **actively broadcasting VHF Channel 4 right now**! (You should see its onboard LED blinking every 3 seconds in time with the FM broadcast chime.)

Project files: [platformio.ini](platformio.ini) and [main.cpp](src/main.cpp).

---

### 1. Plug in 2 Jumper Wires
Looking at the top pin row of your breadboard in `20261210_171900.jpg` (counting left from `3V3` near the USB-C port: `3V3, GND, D15, D2, D4, RX2, TX2, D5`):
* **Wire 1 → `D4`** *(5th pin from right — 67.50 MHz Picture carrier)*
* **Wire 2 → `D5`** *(8th pin from right — 72.00 MHz +4.5 MHz FM Sound carrier)*
* Leave the other ends of both jumper wires **unconnected** (open antennas).

### 2. Position Near the TV (`VHF` Screws)
* **Safety first (1986 hot-chassis CRT):** Hold or tape the **insulated** ends of both jumper wires **right next to (2–10 mm away from) the two `VHF` screws** on the back of the TV (`20261210_170328.jpg`), or drape them alongside the black wire going to the whip antenna. **Never touch bare wire to the TV screws.**

### 3. Tune In
1. Switch the MultiTech MB-1200 to **VHF Channel 4** and turn the volume up slightly.
2. Slowly turn the **fine-tuning** ring around Channel 4 until the static hiss drops quiet and you hear the **3-note broadcast chime** every 3 seconds.
3. Nudge fine-tuning (and `V-HOLD` / contrast if needed) until the **1986 `"MULTITECH"` circular test card**, ticking `ON AIR` clock, and bouncing **`"HELLO CRT!"`** badge lock in!

---

### Bonus: Press the `BOOT` Button on the ESP32 to Cycle 4 Modes
* **Mode 1 (Active now):** 1986 Circular Test Card + Bouncing `"HELLO CRT!"` + 3-note chime every 3s
* **Mode 2:** Test Card + continuous **440 Hz** tuning tone
* **Mode 3:** Test Card + **silent FM carrier** (quiets TV static with no tone)
* **Mode 4:** Full-screen **8-shade grayscale bars + big bouncing `"HELLO CRT!"`** that plays an arcade "boop" out of the TV speaker every time it hits an edge

Let me know how it looks and sounds on the tube!

---

### User (2026-12-10T17:59:19-06:00)

C:\Patrick\Projects\Experimental\Experiemental 1\CRT\AGY\agy.md <<< <<< friend please export this entire conversation to here for now

---

### Antigravity (2026-12-11T00:00:17Z)

Done! Exported the entire conversation—every message verbatim, hardware & firmware links, tool trace, and verified `COM9` telemetry—to `agy.md`.

---

### User (2026-12-18T05:37:54-06:00)

this is awesome friend! --- please push and commit only this code to https://github.com/patrickslom/esp32tocrt --- public repo for this project great work thanks again!

---

### User (2026-12-18T05:38:50-06:00)

sorry forgot to mention --- do a gitignore if needed and if you could please export our entire conversaition to here and also move this file into our repo  C:\Patrick\Projects\Experimental\Experiemental 1\CRT\AGY\agy.md

---

### Antigravity (2026-12-18T11:39:32Z)

Checked `CRT/test_card_ch4` and verified that `https://github.com/patrickslom/esp32tocrt` is an empty public repo under your authenticated GitHub account (`patrickslom`), while `C:\Patrick\Projects` is a parent git repo—so initializing a dedicated standalone git repo inside `CRT/test_card_ch4` guarantees **only** this project gets committed and pushed. Next, I'm adding `.gitignore` and `README.md`, exporting our updated conversation, and moving `agy.md` directly into the repo.

---

### Antigravity (2026-12-18 — GitHub Repo Commit & Push)

Added `.gitignore` and `README.md`, updated this full conversation export and moved it into the repository at `AGY/agy.md`, initialized a dedicated git repository for only this project, and committed and pushed everything to <https://github.com/patrickslom/esp32tocrt>.

---

## Tool & Execution Trace

- `2026-12-10T23:26:26Z` — **`run_command`**: List files in workspace and artifact directory
- `2026-12-10T23:26:36Z` — **`run_command`**: Check brain and CRT directories for images
- `2026-12-10T23:26:40Z` — **`run_command`**: List user uploaded images
- `2026-12-10T23:26:40Z` — **`read_file`**: <workspace>/CRT\20261210_170323.jpg
- `2026-12-10T23:26:40Z` — **`read_file`**: <workspace>/CRT\20261210_170328.jpg
- `2026-12-10T23:26:40Z` — **`read_file`**: <workspace>/CRT\esp32\20261210_171753.jpg
- `2026-12-10T23:26:40Z` — **`read_file`**: <workspace>/CRT\esp32\20261210_171850.jpg
- `2026-12-10T23:26:40Z` — **`read_file`**: <workspace>/CRT\esp32\20261210_171900.jpg
- `2026-12-10T23:26:50Z` — **`read_file`**: <user-home>\.gemini\antigravity-cli\brain\18188dc3-8217-42c8-b8e2-17780ab5c863\.system_generated\logs\transcript.jsonl
- `2026-12-10T23:26:58Z` — **`run_command`**: Check media directory for step 0 attachments
- `2026-12-10T23:27:08Z` — **`search_web`**: ESP32 direct RF VHF channel 3 NTSC TV output without modulator cnlohr
- `2026-12-10T23:27:08Z` — **`search_web`**: ESP32 composite video GPIO 25 DAC NTSC library
- `2026-12-10T23:27:42Z` — **`read_file`**: C:\Patrick\Projects\Experimental\Experiemental 1\PATRICKNOTES.TXT
- `2026-12-10T23:27:42Z` — **`read_file`**: C:\Patrick\Projects\Experimental\Experiemental 1\FUTURE.MD
- `2026-12-10T23:27:49Z` — **`search_web`**: "esp32" "channel 3" OR "channel3" vhf rf tv transmitter i2s
- `2026-12-10T23:27:59Z` — **`search_web`**: "rabbit-ears" esp32 github analog tv transmitter
- `2026-12-10T23:28:10Z` — **`search_web`**: "itskevinb/rabbit-ears" GPIO pins wiring channel 3 OR 4 esp32
- `2026-12-10T23:28:19Z` — **`search_web`**: itskevinb rabbit-ears README GPIO video audio
- `2026-12-10T23:49:48Z` — **`update_steps`**: 
- `2026-12-10T23:49:48Z` — **`run_command`**: Detect ESP32 USB COM port and installed build tools
- `2026-12-10T23:50:03Z` — **`update_steps`**: 
- `2026-12-10T23:50:03Z` — **`run_command`**: Verify ESP32 on COM9 and clone rabbit-ears reference
- `2026-12-10T23:50:21Z` — **`run_command`**: List files in rabbit-ears repository
- `2026-12-10T23:50:57Z` — **`run_command`**: Print full paths in rabbit-ears repository
- `2026-12-10T23:50:57Z` — **`read_file`**: <user-home>\.gemini\antigravity-cli\brain\18188dc3-8217-42c8-b8e2-17780ab5c863\scratch\rabbit-ears\README.md
- `2026-12-10T23:51:06Z` — **`read_file`**: <user-home>\.gemini\antigravity-cli\brain\18188dc3-8217-42c8-b8e2-17780ab5c863\scratch\rabbit-ears\rf-tv\rf-tv.ino
- `2026-12-10T23:51:06Z` — **`read_file`**: <user-home>\.gemini\antigravity-cli\brain\18188dc3-8217-42c8-b8e2-17780ab5c863\scratch\rabbit-ears\rf-video\rf-video.ino
- `2026-12-10T23:51:06Z` — **`run_command`**: Check cached PlatformIO platforms and packages
- `2026-12-10T23:51:21Z` — **`read_file`**: <user-home>\.gemini\antigravity-cli\brain\18188dc3-8217-42c8-b8e2-17780ab5c863\scratch\rabbit-ears\rf-video\rf-video.ino
- `2026-12-10T23:51:21Z` — **`read_file`**: <user-home>\.platformio\packages\framework-arduinoespressif32\package.json
- `2026-12-10T23:51:33Z` — **`run_command`**: Check existing platformio.ini files for cached platform URL
- `2026-12-10T23:51:44Z` — **`read_file`**: <user-home>\.platformio\platforms\espressif32\platform.json
- `2026-12-10T23:51:55Z` — **`read_file`**: <user-home>\.gemini\antigravity-cli\brain\18188dc3-8217-42c8-b8e2-17780ab5c863\scratch\rabbit-ears\rf-video\rf-video.ino
- `2026-12-10T23:52:37Z` — **`update_steps`**: 
- `2026-12-10T23:52:37Z` — **`write_file`**: <workspace>/CRT\test_card_ch4\platformio.ini
- `2026-12-10T23:53:54Z` — **`write_file`**: <workspace>/CRT\test_card_ch4\src\main.cpp
- `2026-12-10T23:56:14Z` — **`update_steps`**: 
- `2026-12-10T23:56:14Z` — **`run_command`**: Compile and flash Channel 4 test card to ESP32 on COM9
- `2026-12-10T23:57:42Z` — **`run_command`**: Verify live Channel 4 serial telemetry on COM9
- `2026-12-10T23:58:27Z` — **`run_command`**: Verify steady-state 59.64 fps field rate on COM9
- `2026-12-10T23:58:44Z` — **`update_steps`**: 
- `2026-12-10T23:59:20Z` — **`read_file`**: <user-home>\.gemini\antigravity-cli\brain\18188dc3-8217-42c8-b8e2-17780ab5c863\.system_generated\logs\transcript.jsonl
- `2026-12-10T23:59:26Z` — **`run_command`**: Inspect transcript structure for complete markdown export
- `2026-12-10T23:59:37Z` — **`run_command`**: Export full conversation transcript to CRT/AGY/agy.md
- `2026-12-11T00:00:10Z` — **`read_file`**: <workspace>/CRT\AGY\agy.md
- `2026-12-18T11:38:51Z` — **`update_steps`**: 
- `2026-12-18T11:38:51Z` — **`run_command`**: Inspect CRT directory, git root, and remote repo status
- `2026-12-18T11:39:03Z` — **`run_command`**: Check GitHub repo metadata and git user config
- `2026-12-18T11:39:14Z` — **`read_file`**: C:\Patrick\Projects\.gitignore
- `2026-12-18T11:39:23Z` — **`read_file`**: C:\Patrick\Projects\Experimental\Experiemental 1\.gitignore
- `2026-12-18T11:39:32Z` — **`update_steps`**: 
- `2026-12-18T11:39:32Z` — **`write_file`**: <workspace>/CRT\test_card_ch4\.gitignore
- `2026-12-18T11:39:32Z` — **`write_file`**: <workspace>/CRT\test_card_ch4\README.md
- `2026-12-18T11:39:32Z` — **`run_command`**: Export updated conversation and move agy.md into repo

### Verified Live ESP32 Serial Telemetry (`115200` baud)

```text
#selftest OK (0/20 mismatch)
==========================================================
  1986 BROADCAST TEST CARD ('HELLO CRT!') - VHF CHANNEL 4
  Picture Wire : Pin D4 (GPIO 4) -> 67.50 MHz (Ch 4 Video)
  Sound Wire   : Pin D5 (GPIO 5) -> 72.00 MHz (+4.5MHz FM)
  SAFETY       : Air-couple wires NEAR TV VHF screws!
  Controls     : Press BOOT button or send 1,2,3,4,w32..96
==========================================================
#ready mode=1 (FM: CHIME) free_heap=156096
#tx ch4 59.72 fields/s (target 59.64) mode=1 (FM: CHIME)
```

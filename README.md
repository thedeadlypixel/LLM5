![LLM5 - AI in your pocket](assets/logo.png)

# LLM5 - AI Chat on Cardputer & ADV
Standalone AI chat firmware for **M5Stack Cardputer Adv** (ESP32-S3, no PSRAM needed) — English UI, streamed replies from the FreeAI API, chat history on microSD.
Created by **Dead Red Pixel Studio** ( [thedeadlypixel](https://github.com/thedeadlypixel) ) — [deadredpixelstudio.com](https://deadredpixelstudio.com)

> **Not a FreeAI product.** LLM5 is an independent, open-source project. It is not made by, affiliated with, sponsored or endorsed by FreeAI. LLM5 is a client that calls the public FreeAI API ( [freeai.com](https://freeai.com) ) with your own FreeAI API key, so FreeAI's own terms and privacy policy apply to that service.

## Features
* **FreeAI streaming chat** — calls FreeAI's OpenAI-compatible `/api/v1/chat/completions` with `stream: true`; replies appear as they arrive and save to SD at the same time
* **3 models** — `auto/chat:free` (fast), `auto/coding:free` (coding), `auto/reasoning:free` (reasoning)
* **Chat history** — stored on microSD under `/llm5/chats/`; recent chats, resume, scroll back through older messages, delete
* **Easy setup** — captive portal web page from your phone (`LLM5-setup` Wi-Fi) or on-device keyboard setup
* **English UI** — dark interface with a black background, status bar (Wi-Fi, battery), key hints on every screen
* **Credits screen** — Settings -> Credits

## Screens
1. **Splash** — logo and a 2-second loading bar; the SD card is checked after the splash
2. **SD card error** — shown if the card is missing (`enter` retries, never formats)
3. **Setup** (3 steps) — Wi-Fi network (scan list or manual SSID), FreeAI API key check, model select
4. **Home** — status bar, `> new chat` button with current model, recent chats list
5. **Chat** — user bubbles right (orange), assistant bubbles left, streaming cursor, `thinking` dots, timestamps, scroll bar, single-line input with send button
6. **Settings** — Model, Wi-Fi, API key, Reset setup, Credits; Wi-Fi status (IP) at the bottom
7. **Credits** — Dead Red Pixel Studio, `deadredpixelstudio.com`, `github.com/thedeadlypixel/LLM5`

## Controls
| Key | Function |
| **letters / digits** | Type text, enter SSID/password/key |
| **fn + `** | Back / Esc (leave chat, cancel streaming, go back a step) |
| **fn + ; / .** | Up / Down (list select, chat scroll) |
| **fn + , / /** | Left / Right |
| **enter** | Open / send / confirm |
| **backspace** | Delete a character while typing (hold to repeat); acts as back in menus and empty fields; on Home deletes the selected chat |
| **tab** | Open settings from Home |

The device keyboard types ASCII only. All Unicode text from the model (Turkish characters included) is rendered correctly.

## Building
Built with [PlatformIO](https://platformio.org/) and Arduino framework for ESP32-S3.
```shell
pio run -e cardputer-adv        # Compile
pio device monitor -b 115200    # Serial console
```

### Dependencies
* [M5Cardputer](https://github.com/m5stack/M5Cardputer)
* [M5Unified](https://github.com/m5stack/M5Unified)
* [M5GFX](https://github.com/m5stack/M5GFX)
* [ArduinoJson](https://github.com/bblanchon/ArduinoJson)

These are resolved automatically by PlatformIO via `platformio.ini`.

## Flashing

Two prebuilt files sit at the repository root. Pick the one that matches your installer:

| Installer | File | How |
| **M5Launcher** (SD card or the Launcher's online list) | `LLM5.bin` | Copy `LLM5.bin` to the microSD card root and pick it in M5Launcher. The Launcher stays in place. |
| **M5Burner / WebBurner** (stand-alone, market) | `LLM5-m5burner.bin` | Flash at `0x0`. This is a full image and replaces the whole flash, including the Launcher. |
| **esptool** to the Launcher slot | `LLM5.bin` | Write at `0x660000` (command below). |

### M5Launcher
Copy `LLM5.bin` from the repository root to the microSD card, then open M5Launcher and start it from the SD card list.
LLM5 can also be listed in the Launcher's online search once it is published in the M5Stack firmware market; the Launcher then installs the app into its own slot.

### esptool (Launcher slot)
The firmware is written to the Launcher's `llm500` slot at `0x660000`, so the factory Launcher is kept.
Do **not** use `pio run -t upload`; it overwrites the Launcher.

```shell
# Copy the built firmware
cp .pio/build/cardputer-adv/firmware.bin LLM5.bin

# Write to slot 0x660000
python ~/.platformio/packages/tool-esptoolpy/esptool.py \
  --chip esp32s3 -p /dev/cu.usbmodem1301 -b 460800 \
  write_flash 0x660000 LLM5.bin
```

`/dev/cu.usbmodem1301` depends on your machine (`ls /dev/cu.usbmodem*`). The slot holds up to 1,376,256 bytes.

If writing does not start: power OFF, hold `G0`, power ON, release `G0`, then run the command again.

### M5Burner
For M5Burner / WebBurner (burner.m5stack.com) use the merged image `LLM5-m5burner.bin` at the repository root.
It is a full flash image for address `0x0` (bootloader, partition table, boot_app0, application), so burning it replaces the whole flash, including the Launcher.
The market cover image is `assets/m5burner-cover.png` (1280×720, 16:9).
To keep the Launcher, flash `LLM5.bin` to `0x660000` instead, or install `LLM5.bin` from M5Launcher.

## SD card
A FAT32 microSD card is **required**.
```
/llm5/
  config.json                 Wi-Fi, API key, model
  chats/
    <id>.llm5                 one file = one chat
```

`config.json`:
```json
{
  "wifi_ssid": "HomeWifi",
  "wifi_pass": "...",
  "api_key": "fai_...",
  "model": "auto/chat:free"
}
```
`.llm5` files have a fixed-width header line (`LLM5`, id, created, updated, model, title; tab-separated) followed by one message per line (`u` or `a`, unix time, JSON-escaped text).

## First-time setup
On first boot (no valid config) the setup screen opens and the device starts an open Wi-Fi access point named `LLM5-setup`.
1. Join `LLM5-setup` from your phone.
2. Open `http://192.168.4.1` (captive portal opens it automatically).
3. Enter Wi-Fi network, password, FreeAI API key and model; press **save and connect**.
4. Settings are written to `/llm5/config.json`, the access point closes and the device connects.

Or use the keyboard: press `enter` on the setup screen and follow the 3 steps (Wi-Fi -> API key -> model).

## Desktop simulator
The UI can be built and previewed on macOS without hardware. `sim/` compiles the real `src/app.cpp`, `src/ui/display.cpp` and fonts against fake hardware (Wi-Fi, SD, keyboard, AI stream).
```shell
./sim/build.sh
./sim/llm5-sim --configured --demo
```
Keys: arrows, `enter`, `esc`, `backspace`, `tab`, `F12` saves a screenshot to `/tmp/llm5-shot.png`.
A scripted run can take screenshots too:
```shell
./sim/llm5-sim --configured --demo \
  --script "wait:6000,shot:/tmp/home.png,enter,text:hello,enter,wait:2500,shot:/tmp/chat.png"
```

## Notes and limits
* Text only (no voice input/output).
* RAM is limited (no PSRAM): the full chat stays on disk and is loaded on screen in windows (~30 KB on screen, ~180 KB sent as context to the API).
* Wi-Fi 2.4 GHz only.
* TLS uses the embedded ISRG Root X1 certificate; time is set by SNTP (`<+03>-3`).
* The device keyboard cannot enter Turkish characters; the on-screen text supports them.
* Fonts are generated from DejaVu Sans and Chakra Petch by `tools/gen_fonts.py`; the logo bitmap by `tools/gen_logo.py`.

## API key: where it is stored and how safe it is
LLM5 never ships with an API key. Each user enters their own FreeAI token.

**Where the key lives**
* `/llm5/config.json` on the microSD card, as plain text (`api_key` field). Nothing else on the card, and no chat file, contains the key.
* In RAM while the device runs.
* Not in the firmware, not in this repository, and never printed to the USB serial console.
* On screen it is masked: Settings shows only the last 4 characters (e.g. `••••ab12`).

**Where the key is sent**
* Only to `https://www.freeai.com` (API key check and chat requests), over HTTPS with certificate verification against the embedded ISRG Root X1 certificate. No other server receives it.
* If you set the device up from your phone, the key is sent over the local `LLM5-setup` Wi-Fi access point (open network, plain HTTP to `192.168.4.1`) and then saved. Do the first setup in a place you trust.

**What this means**
* Anyone who holds the SD card can read the key. There is no encryption; a device without secure boot has no safe place to keep a secret.
* Use a dedicated FreeAI token for LLM5 and revoke it in FreeAI settings (Settings → API) if the card is lost, or when you stop using the device.
* Chat text and the key travel together to FreeAI, and FreeAI's docs note that some model providers may train on prompts. Do not send secrets you cannot share.

## License
MIT

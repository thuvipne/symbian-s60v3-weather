# Weather for Nokia E72 / Symbian S60v3 (v4.9 — English & Arabic)

A modern, lightweight native Symbian C++ weather application built for **Nokia E72** and **Symbian S60v3 FP2 (320×240)** devices, powered by the free **Open-Meteo API** over plain HTTP (port 80) — **no TLS patch required**.

> **Edition:** Bilingual **English & Arabic (العربية)** in a single installer with instant in-app language switching (`mod by Zu N Zu`).

---

## Features

- **Bilingual English + Arabic (In-App Switching)**
  - Single `.sisx` installer containing both English and Arabic.
  - Auto-detects phone language on first launch (Arabic devices start in Arabic with Riyadh/Cairo/Dubai/Mecca defaults; others start in English with London/New York/Tokyo/Paris defaults).
  - Switch instantly anytime via **Options → `Language (العربية)` / `اللغة (English)`** — updates UI, menus, dialogs, city search language, and 10-day Calendar notes without losing saved cities.
  - Proper right-to-left (RTL) Arabic ordering and contextual glyph shaping via Symbian's native `TBidiText` (`gdi.dll`).
- **No TLS Patch Needed**
  - Uses a custom non-blocking asynchronous HTTP/1.0 TCP client (`RSocket` + `RConnection`) on port 80 directly against `api.open-meteo.com` and `geocoding-api.open-meteo.com`.
- **Fullscreen 320×240 Atmospheric UI**
  - Dynamic day/night sky gradients synced with local sunrise/sunset times, live weather icons, and real astronomical lunar phase rendering.
  - **Today tab:** Hero weather ring, current temperature, high/low, sunrise/sunset, lunar phase + illumination %, and 10-row metrics card (Feels like, High/Low, Rain chance, Precipitation, Humidity, color-coded UV index, Wind speed, Wind direction, Cloud cover, Station & update time).
  - **Hourly tab:** 24-hour temperature curve chart + 48-hour scrollable forecast list.
  - **10 Days tab:** 10-day forecast table with temperature range bars and selected-day details.
- **10-Day Home Screen / Calendar Sync**
  - Automatically clears previous weather notes (including legacy Foreca notes) and writes fresh 10-day weather entries to the Symbian Calendar so live weather appears on the E72 Home Screen.
- **Background Operation & Auto-Start**
  - Auto-starts silently at phone boot (`c:\private\101f875a\import\[2000e028].rsc`).
  - Pressing the Right Softkey hides the app to the background for scheduled updates (`Off`, `30m`, `1h`, `3h`, `6h`, `12h`, `24h`).
  - Hidden from the long-press Home Fast Swap Window (`HideApplicationFromFSW(ETrue)`).
- **Silent IAP Connection & Multi-City Management**
  - Native CommsDb Access Point (IAP) selector remembers your Wi-Fi / mobile connection with zero repeat prompts.
  - Global online city search (Open-Meteo Geocoding) with offline `city.d01` fallback, plus fast multi-city deletion using `OK` or the E72 `Backspace/Delete` key.
- **Zero External Runtime Dependencies**
  - Custom `euser.dll`-backed C runtime subset (`symbian_crt.cpp`) — zero `estlib.dll` dependency and zero Writable Static Data (WSD).

---

## Download & Installation

1. Download [Weather_E72_v4_9_EN_AR_ZuNZu.sisx](release/Weather_E72_v4_9_EN_AR_ZuNZu.sisx).
2. Transfer the `.sisx` file to your Nokia E72 / S60v3 device and install it.
   - *(The package is self-signed; install on a hacked/jailbroken Symbian device or re-sign with your own certificate if needed.)*
3. On first launch, choose your Wi-Fi or mobile Access Point (or configure it anytime in **Options → Access point (IAP)**).
4. To switch languages anytime, press **Left Softkey (Options) → `Language (العربية)`** or **`اللغة (English)`**.

> **Note for Arabic display:** Your Nokia E72 / S60v3 firmware must include an Arabic-capable system font (standard on Middle East / Arabic ROMs or devices with a multilingual font installed).

---

## Controls

| Key | Action |
|---|---|
| **Left / Right D-Pad** or **`1` / `2` / `3`** | Switch between **Today**, **Hourly**, and **10 Days** tabs |
| **Up / Down D-Pad** | Scroll hourly / daily forecast items |
| **Center / OK** | Refresh weather immediately |
| **Left Softkey** | Open **Options** menu |
| **Right Softkey** | Hide app to background (keeps auto-update running) |
| **Backspace / Delete** *(in Delete cities)* | Quickly delete highlighted city |

---

## Project Structure

```text
├── src/
│   ├── weather_app.h / .cpp      # Avkon UI, fullscreen canvas renderer, menus & dialogs
│   ├── weather_gfx.h / .cpp      # Anti-aliased sky, weather icons, moon phase renderer
│   ├── weather_model.h / .cpp    # Open-Meteo JSON/HTTP parser, astronomy & EN/AR strings
│   ├── weather_net.h / .cpp      # Async TCP HTTP/1.0 client & persistent settings store
│   ├── weather_cal.h / .cpp      # 10-day Symbian Calendar sync helper
│   └── symbian_crt.cpp           # Minimal euser.dll C runtime (no estlib.dll)
├── resources/
│   ├── WeatherApp.hrh            # Menu command IDs
│   ├── WeatherApp.rss            # Bilingual EN + AR Symbian UI resources
│   ├── WeatherApp_reg.rss        # App registration resource (UID 0x2000E028)
│   └── 2000e028_startup.rss      # Auto-start at boot registration
├── assets/
│   ├── ForecaWeather_2000E028_reg.mif  # Application icon
│   └── city.d01                        # Offline fallback city database
├── packaging/
│   ├── Weather_E72.pkg           # Symbian SIS package definition
│   └── build.bat                 # End-to-end Windows build script
└── release/
    └── Weather_E72_v4_9_EN_AR_ZuNZu.sisx
```

---

## Building from Source

### Prerequisites (Windows)
- **S60 3rd Edition FP2 SDK v1.1** (`C:\S60\devices\S60_3rd_FP2_SDK_v1.1` or set `S60_SDK`)
- **ARM Symbian GCCE toolchain** (`arm-none-symbianelf-g++` / `arm-none-symbianelf-ld`, e.g., GCC 15.2.0 at `C:\gcc-15.2.0` or set `GCCE_DIR`)

### Build Steps
```bat
cd packaging
build.bat
```

To also sign the resulting `.sis` automatically into a `.sisx`:
```bat
set SIGN_CER=path\to\your.cer
set SIGN_KEY=path\to\your.key
cd packaging
build.bat
```

Outputs are generated in `out/` (`ForecaWeather_2000E028.exe`, compiled `.r01`/`.rsc` resources, and `.sis`/`.sisx`).

---

## Credits & Data Source

- Weather & geocoding data provided by [Open-Meteo](https://open-meteo.com/) (CC BY 4.0).
- Developed & modified by **Zu N Zu**.
- Licensed under the [MIT License](LICENSE).

# CYDServerMonitor

Real-time NAS / Windows Server hardware monitor using a **Cheap Yellow Display (CYD / ESP32-2432S028)** over Wi-Fi, paired with a lightweight native **C++ Windows Service** compatible with **Windows Server 2008 R2** and newer.

---

## Repository Structure

```text
source/
├── CYDServerAgent/   # Production C++ Windows Service + TCP NDJSON stream & HTTP server (VS2019)
├── CYDDisplay/       # ESP32 PlatformIO firmware (TFT_eSPI + XPT2046 Touch + ArduinoJson)
└── ServerPoC/        # Win32 GUI Proof-of-Concept for local sensor & SMART testing (VS2019)
```

---

## Features

### Server (`CYDServerAgent`)
- **Zero-dependency native C++17** (static CRT `/MT`, targets `_WIN32_WINNT=0x0601` / Server 2008 R2+).
- **Windows Service** (`--install` / `--uninstall`) or interactive console (`--console`).
- **Metrics collected:**
  - CPU usage (`%`), RAM (`Used / Total GB`), System Uptime, Hostname
  - Network RX / TX (`KB/s`) via `GetIfTable2`
  - Physical Disk Read / Write (`KB/s`) via PDH (`\PhysicalDisk(_Total)`)
  - Active SMB client sessions via `NetSessionEnum`
  - Fixed volumes & DrivePool capacity (`C:`, `D:`, etc.) via `GetDiskFreeSpaceExW`
  - Per-drive **SMART Temperature & Health** (Attributes `194`/`190` + `5`/`197`/`198`) with fallback chain:
    1. `SMART_RCV_DRIVE_DATA`
    2. `IOCTL_ATA_PASS_THROUGH`
    3. `IOCTL_SCSI_PASS_THROUGH_DIRECT` (SAT-16 `0x85` & SAT-12 `0xA1` for USB bridges)
    4. `StorageDeviceTemperatureProperty` (Win10+)
  - Automatically filters virtual/pool disks (e.g., StableBit DrivePool `COVECUBE` / `BusTypeVirtual`).
- **Dual Endpoints:**
  - **TCP NDJSON Stream** on port `8087` (pushes 1 compact JSON line per second to connected CYDs).
  - **HTTP JSON** on port `8086` (`GET /metrics.json` for browser debugging).

### Display (`CYDDisplay`)
- Built for **ESP32-2432S028 (2-USB: micro-USB + USB-C)** (`ST7789`, 320×240 landscape).
- **Touchscreen page switching** (`XPT2046` on `HSPI`) or **BOOT** button:
  - **Page 1/2:** CPU %, RAM, NET R/T, DISK I/O R/W, SMB count, and **STORAGE TEMPS** (up to 6 drives with health dot & color-coded temperature pills).
  - **Page 2/2:** **VOLUMES & CAPACITY** progress bars.
- **4-tier NAS temperature color scale:**
  - `< 45 °C`: Green (Cool)
  - `45–51 °C`: Yellow (Warm / normal 7200 RPM NAS load)
  - `52–59 °C`: Amber (High temp warning)
  - `≥ 60 °C`: Red (Critical)

---

## Setup

### 1. Build & Install `CYDServerAgent` (Server)
1. Open `CYDServerAgent/CYDServerAgent.sln` in Visual Studio 2019+ and build **`Release | x64`**.
2. Copy `CYDServerAgent.exe` to your server (e.g., `C:\CYDServerAgent\`).
3. Open Windows Firewall for TCP ports `8086` and `8087` (Administrator Command Prompt):
   ```cmd
   netsh advfirewall firewall add rule name="CYDServerAgent HTTP" dir=in action=allow protocol=TCP localport=8086
   netsh advfirewall firewall add rule name="CYDServerAgent TCP" dir=in action=allow protocol=TCP localport=8087
   ```
4. Test interactively, install, or uninstall as an auto-start Windows Service:
   ```cmd
   CYDServerAgent.exe --console
   CYDServerAgent.exe --install
   sc start CYDServerAgent
   CYDServerAgent.exe --uninstall
   ```
5. Optional: edit `CYDServerAgent.ini` (auto-created beside the `.exe`) to adjust `http_port`, `tcp_port`, or `interval_ms`.

### 2. Build & Flash `CYDDisplay` (ESP32)
1. Copy `CYDDisplay/include/secrets.example.h` to `CYDDisplay/include/secrets.h` and set your Wi-Fi credentials and server IP (`SERVER_HOST`, `SERVER_PORT = 8087`).
2. Build and upload with PlatformIO:
   ```powershell
   pio run -d CYDDisplay -t upload
   ```
   *(If your 2-USB CYD batch uses an ILI9341 panel instead of ST7789, switch `ST7789_DRIVER=1` to `ILI9341_2_DRIVER=1` in `CYDDisplay/platformio.ini`.)*

# BaldSense on Unexpected Maker FeatherS3

ESPHome firmware for the **original FeatherS3** and **BaldSense v3 wing**.
Uses the encrypted Home Assistant native API, Wi-Fi and password-protected OTA.
No Adafruit IO account or MQTT broker is required. The microphone is omitted.
The target has 16 MB flash and 8 MB **quad SPI PSRAM**, as specified by its
[board configuration](https://github.com/adafruit/circuitpython/blob/main/ports/espressif/boards/unexpectedmaker_feathers3/mpconfigboard.mk).

## Supported hardware

| Device/function | ESPHome entities/behavior |
| --- | --- |
| SHT30, `0x44` | Temperature and relative humidity; heater disabled |
| APDS9960, `0x39` | Clear/red/green/blue light, proximity, four directional gestures, estimated illuminance and color temperature |
| DS3231MZ, `0x68` | Battery-backed clock and chip temperature; also compatible with DS3231 |
| Wing battery divider | Battery voltage; divider enabled only during a measurement |
| Wing USB divider | USB voltage and power-present indication with hysteresis |
| microSD detect switch | Card insertion indication |
| ESPHome diagnostics | Wi-Fi signal, uptime, API connection, local time and restart button |

This is an always-awake Home Assistant node. Deep sleep and SD filesystem/CSV
logging from CircuitPython are not implemented. The SD slot is not a sensor;
only its insertion switch is monitored. FeatherS3 onboard ambient-light and
battery-monitor circuits are separate from the wing circuits used here.

## GPIO mapping

Checked against the v3 schematic netlist, [CircuitPython firmware](../feathers3-cp/code.py)
and [CircuitPython's FeatherS3 pin definitions](https://github.com/adafruit/circuitpython/blob/main/ports/espressif/boards/unexpectedmaker_feathers3/pins.c).
**Feather `D` labels are not ESP32 GPIO numbers.** The vertical STEMMA connector
uses a different bus; the wing uses the header I2C bus.

| Wing signal | Feather alias | ESP32 GPIO |
| --- | --- | --- |
| SDA / SCL | SDA / SCL | 8 / 9 |
| Load_SW_En | D13 | 11 |
| Batt_Meas_En | D16 / A2 | 14 |
| Batt_Meas | A1 | 18 |
| VUSB_Meas | A0 | 17 |
| SD_CD | D18 / A4 | 6 |
| SD_CS (unused) | D19 / A5 | 5 |
| SD_CLK / SD_DIn / SD_DOut (unused) | SCK / MOSI / MISO | 36 / 35 / 37 |

The internal wing-power switch initializes before the I2C bus. A blocking 10 ms
startup settling delay completes before bus scanning or sensor setup. The battery
enable drives the NPN/PNP divider switch high, waits 10 ms, samples, then drives
low to turn it off. Both 10k/10k dividers multiply calibrated ADC volts by 2.
GPIO17/18 use the ESP32-S3 ADC2 oneshot driver under ESP-IDF; confirm readings
with Wi-Fi active during bench validation.

## Configure and build on Windows

Use Python 3.11 or newer and PowerShell. ESPHome is pinned in
[requirements.txt](requirements.txt). Run from this directory:

```powershell
Copy-Item secrets.yaml.example secrets.yaml
# Edit secrets.yaml: Wi-Fi credentials, a base64 32-byte API key and OTA password.
python -c "import base64,secrets; print(base64.b64encode(secrets.token_bytes(32)).decode())"

.\build.ps1 -Action Config
.\build.ps1 -Action Compile
```

Set the node name, friendly name, timezone and polling intervals in
[baldsense.yaml](baldsense.yaml). Use a unique name for each node.

[build.ps1](build.ps1) creates an isolated Python environment, stages the source
and secrets, and sets the ESPHome, PlatformIO, ESP-IDF, pip and temporary paths
under `C:\Users\balde\tmp\baldsense-esphome`. Build products stay outside Dropbox.
It restores the shell environment afterward. Keep using this wrapper instead of
running ESPHome directly in the repository. `-WorkRoot` overrides the location;
the wrapper rejects paths inside Dropbox. Credentials also exist in the staged
copy and firmware binary, so treat that temporary directory as private.

To validate and compile without personal credentials:

```powershell
.\build.ps1 -Action Config -TestSecrets
.\build.ps1 -Action Compile -TestSecrets
```

These images contain dummy credentials and are not deployable. `Upload` refuses
`-TestSecrets` and always recompiles using the real secrets before flashing.

## Flash and connect

1. Back up anything needed from `CIRCUITPY`; flashing replaces CircuitPython.
2. Connect the FeatherS3 by USB. If needed, hold BOOT, tap RESET, then release BOOT
   to enter the ROM bootloader. Find its COM port in Device Manager.
3. Flash and inspect the logs:

   ```powershell
   .\build.ps1 -Action Upload -Device COM7
   .\build.ps1 -Action Logs -Device COM7
   ```

4. Add the discovered ESPHome device in Home Assistant and enter the API key.
   If discovery is unavailable, add the node by IP address.
5. Later updates can use `-Action Upload -Device 192.168.1.123` over Wi-Fi.

Serial logging uses the ESP32-S3 USB Serial/JTAG interface. The COM port can
change after flashing. USB factory and OTA binaries are generated beneath
`C:\Users\balde\tmp\baldsense-esphome\build\baldsense-feathers3\.pioenvs\baldsense-feathers3`.
Use the wrapper to select the correct image automatically.

## Measurement and clock details

APDS light and proximity entities are percentages of their ADC range, not lux
or distance. Derived illuminance uses the same RGB-to-XYZ coefficients as the
[CircuitPython color utility](https://github.com/adafruit/Adafruit_CircuitPython_APDS9960/blob/main/adafruit_apds9960/colorutility.py).
It is explicitly an **estimate**, dependent on gain, integration time, spectrum
and optics. It is not calibrated photometry. The calculation restores raw counts
from ESPHome percentages and runs after blue is published, so RGB and clear come
from one measurement. Dark, invalid or saturated readings cannot produce a
meaningful color temperature; those report unavailable. Changing ambient gain
changes the illuminance scale. Gesture directions follow sensor orientation;
their on-state lasts 250 ms so the API's 100 ms batching does not collapse the
driver's immediate on/off pulse.
RTC temperature is chip temperature for diagnostics, not the room-temperature
measurement. Battery voltage is not a state-of-charge estimate.

The local [RTC component](components/baldsense_ds3231/ds3231.cpp) uses the DS3231
status register to reject a clock with its oscillator-stop flag set, supports
12/24-hour register decoding, and reads signed quarter-degree temperature data.
Network time is stored in UTC; the configured timezone only affects display.
RTC data bootstraps the system clock without repeatedly replacing network time.
I2C failures retry on subsequent polls. Writes update only the seven calendar
registers, enable the backup oscillator and clear OSF after a successful write,
preserving alarm and output configuration.

**Migration:** CircuitPython stored local wall time in the RTC. Let the ESPHome
node obtain network time at least once before relying on RTC-only startup.
Allow DNS and NTP access. An unset/stopped RTC remains invalid until network time
arrives. RTC backup retention depends on the wing's RTC battery-select jumper
and the selected battery supply. There is no automatic reboot just because
Wi-Fi or Home Assistant is unavailable.

## Validation and bench checks

Validated on 2026-11-29 with ESPHome 2026.6.5 and ESP-IDF 5.5.4: configuration
validation, the full ESP32-S3 build and both native test suites passed. The final
build used 50,608 bytes of internal RAM and 857,647 bytes of application flash.
Test binaries contain dummy credentials; rebuild with real secrets before use.

To rerun the native [math tests](tests/test_math.cpp) and RTC driver tests, use a
Visual Studio Developer PowerShell from this directory (all outputs go outside Dropbox):

```powershell
$testDir = 'C:\Users\balde\tmp\baldsense-esphome\tests'
New-Item -ItemType Directory -Force $testDir | Out-Null
cl /nologo /EHsc /std:c++17 /W4 tests/test_math.cpp "/Fo$testDir/test_math.obj" "/Fe$testDir/test_math.exe"
if ($LASTEXITCODE -eq 0) { & "$testDir/test_math.exe" }
cl /nologo /EHsc /std:c++17 /W4 /Itests/stubs tests/test_rtc.cpp "/Fo$testDir/test_rtc.obj" "/Fe$testDir/test_rtc.exe"
if ($LASTEXITCODE -eq 0) { & "$testDir/test_rtc.exe" }
```

Tests cover leap days, century handling, invalid BCD, 12 AM/PM, UTC calendar
round trips, signed RTC temperature, darkness, saturation and RGB conversion.
The [RTC driver tests](tests/test_rtc.cpp) compile the actual driver against
small fake ESPHome/I2C interfaces to check oscillator-stop rejection, register
write boundaries, alarm preservation, invalid time and bus-error recovery.
Compilation does not establish electrical accuracy or on-device operation.
After flashing:

- Confirm 8 MB of quad PSRAM and I2C devices `0x39`, `0x44` and `0x68`, with no component errors.
- Compare temperature/humidity against a reference; cover and illuminate the
  APDS9960, move a hand near it, and verify all four gesture events.
- Compare battery/USB voltage against a multimeter with Wi-Fi connected, and
  check insertion/removal of an SD card. USB absence needs battery-powered testing.
- Observe network-time synchronization, then power-cycle without network access
  while keeping the RTC backup supply connected. Confirm correct local time.
- Verify Home Assistant entities, USB logs and a subsequent OTA update.

No hardware has been flashed or bench-tested as part of source development.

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

On battery or USB, the node wakes, powers the wing, collects a fresh sample and attempts
to report it to Home Assistant. If reporting times out, it appends the sample to
the SD card before switching off the wing and entering deep sleep. By default
the node sleeps for 10 minutes between reports on either power source to limit
heating of the wing.
FeatherS3 onboard ambient-light and battery-monitor circuits are separate from
the wing circuits used here.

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
| SD_CS | D19 / A5 | 5 |
| SD_CLK / SD_DIn / SD_DOut | SCK / MOSI / MISO | 36 / 35 / 37 |

The [cycle controller](components/baldsense_cycle/baldsense_cycle.cpp) owns GPIO11
(active-high wing enable) and GPIO14 (battery-divider enable). It releases sleep
holds and enables the wing before the I2C bus initializes. A blocking 10 ms
startup settling delay completes before bus scanning or sensor setup. The battery
enable drives the NPN/PNP divider switch high, waits 10 ms, samples, then drives
low to turn it off. Both 10k/10k dividers multiply calibrated ADC volts by 2.
The snapshot stores these corrected voltages for both SD and Home Assistant.
Replaying it after a connection or reconnect must not run the filters again.
GPIO17/18 use the ESP32-S3 ADC2 oneshot driver under ESP-IDF; confirm readings
with Wi-Fi active during bench validation.

## Configure and build on Windows

Use Python 3.11 or newer and PowerShell. ESPHome is pinned in
[requirements.txt](requirements.txt). On a fresh checkout, create the local
configuration from [baldsense.yaml.example](baldsense.yaml.example). Git ignores
`baldsense.yaml` and `secrets.yaml`. Run from this directory:

```powershell
Copy-Item baldsense.yaml.example baldsense.yaml
Copy-Item secrets.yaml.example secrets.yaml
# Edit secrets.yaml: Wi-Fi credentials, a base64 32-byte API key and OTA password.
python -c "import base64,secrets; print(base64.b64encode(secrets.token_bytes(32)).decode())"

.\build.ps1 -Action Config
.\build.ps1 -Action Compile
```

Set the node name, friendly name, timezone and polling intervals in
`baldsense.yaml`. Use a unique name for each node.

[build.ps1](build.ps1) creates an isolated Python environment, stages the source
and secrets, and sets the ESPHome, PlatformIO, ESP-IDF, pip and temporary paths
under `C:\Users\balde\tmp\baldsense-esphome`. Build products stay outside Dropbox.
It restores the shell environment afterward. Keep using this wrapper instead of
running ESPHome directly in the repository. `-WorkRoot` overrides the location;
the wrapper rejects paths inside Dropbox. Credentials also exist in the staged
copy and firmware binary, so treat that temporary directory as private.

To validate and compile without personal credentials, create `baldsense.yaml`
as above and skip the `secrets.yaml` step:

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

4. Add the discovered ESPHome device in Home Assistant and enter the value of
   `api_encryption_key` from your local secrets file, without the YAML quotes.
   For a stale discovery entry, close that dialog and use **Settings → Devices &
   services → Add integration → ESPHome** to enter the current IP and port `6053`.
   The discovered-device encryption dialog itself does not have an IP field.
5. Later updates can use `-Action Upload -Device 192.168.1.123` over Wi-Fi.
   The node must be awake when the upload starts. The wrapper compiles first;
   press RESET as the upload begins to wake a sleeping node, or flash by USB.

Serial logging uses the ESP32-S3 USB Serial/JTAG interface. The COM port can
change after flashing. USB factory and OTA binaries are generated beneath
`C:\Users\balde\tmp\baldsense-esphome\build\baldsense-feathers3\.pioenvs\baldsense-feathers3`.
Use the wrapper to select the correct image automatically.

## Reporting cycle, USB operation and SD fallback

Timing and USB behavior are substitutions at the top of `baldsense.yaml`:

| Setting | Default | Meaning |
| --- | --- | --- |
| `sleep_interval` | `10min` | Sleep duration after each completed cycle on battery or USB; awake time is additional |
| `ha_timeout` | `60s` | Reporting deadline measured from the start of the sample cycle |
| `sample_timeout` | `10s` | Maximum wait for fresh sensor updates; failed channels become blank CSV fields |
| `stay_awake_on_usb` | `"false"` | Set to `"true"` to keep the node awake on USB for maintenance |
| `sensor_interval` | `60s` | Polling interval while awake; also the report interval in USB maintenance mode |

Each cycle explicitly requests sensor measurements, including a switched battery
measurement. Slow or unavailable sensors cannot prevent the reporting deadline
from expiring. The frozen sample is republished after a client identifying itself
as `Home Assistant` connects and an API state subscription exists. It then allows
a three-second delivery window. A disconnect during that window retries within
the same deadline; without a completed window, it uses SD fallback. A standalone
log viewer or an ordinary `aioesphomeapi` client does not count as Home Assistant.

This is **best-effort native API delivery**, not an acknowledgement that Home
Assistant's recorder has persisted every sample. Client names are identification,
not authentication (the encrypted API still authenticates the connection). The
pinned ESPHome API exposes subscription presence globally rather than per client.
The grace period plus ESPHome's orderly API teardown permits queued data to drain,
but does not provide end-to-end database acknowledgement.

When reporting times out, the controller makes one SD mount/append attempt using
the header SPI pins on SPI2 at 4 MHz. Use an already formatted FAT32 card. It
appends to `/fallback.csv` on the card, adding a header only for an empty file.
The row contains schema version, node name, UTC Unix timestamp, time-valid flag,
uptime in milliseconds, `ha_timeout` reason, temperature/humidity, RTC temperature,
raw light/proximity percentages, derived illuminance/color temperature, voltages
and Wi-Fi RSSI. Invalid/unreceived readings are empty, never copied from a prior
cycle. An invalid RTC produces an empty timestamp and `time_valid=0`; uptime is
not a replacement wall-clock timestamp. Allow a network time sync before relying
on offline timestamps, and provide RTC backup power.

The SD writer flushes, syncs, closes and unmounts before wing power is removed.
It never formats a card or overwrites existing rows. It refuses a file with an
incompatible header or a partial final row; preserve/repair that file on a computer
before further logging. A missing, full or faulty card logs an explicit failure
and the battery node still sleeps. SD operations use a one-second command timeout;
mount/write/unmount time and up to five seconds of API shutdown are additional to
`ha_timeout`. Sudden power loss or card removal during a write can still damage a
FAT filesystem. Historical rows remain on the card for manual retrieval; they are
not replayed into Home Assistant or deleted automatically.

After component teardown, the controller floats the I2C/SPI/card-detect pins,
drives GPIO14 and GPIO11 low and holds these states during deep sleep. The next
boot releases those holds and reapplies the wing startup delay. Measure actual
sleep current and the switched rail on hardware; compilation cannot establish
leakage or power isolation. The RTC must retain backup power while the wing is off.

USB presence uses 4.0/3.5 V hysteresis and is checked about once per second
while awake. Plugging in USB is **not** a configured wake source. Wait for the
timer or press RESET. An OTA transfer already in progress pauses the cycle.

For continuous logging or repeated OTA updates, flash with
`stay_awake_on_usb: "true"`. In this mode, USB power keeps the wing on between
reports and removing USB starts a fresh cycle before sleep. Flash with the
default setting again to resume sleeping on USB.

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

`Temperature` comes from the wing's SHT30 at `0x44`, not the FeatherS3.
`RTC Temperature` is the DS3231's chip temperature, a separate diagnostic.
Keeping the Feather awake can warm the wing even in open air. Leave the node
beside a reference thermometer and compare after two or three sleep intervals
on either power source, not immediately after flashing.
Avoid a fixed offset that would also affect cool, battery-powered samples.

Battery voltage is not a state-of-charge estimate.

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

Battery-cycle and SD additions passed ESPHome configuration validation, a full
ESP32-S3 build and all three native test suites on 2026-11-29, using ESPHome
2026.6.5 and ESP-IDF 5.5.4. The build used 51,028 bytes of internal RAM and 933,275
bytes of application flash. It was not flashed as part of this change; hardware
checks below remain outstanding. Test binaries contain dummy credentials; rebuild
with real secrets before use.

To rerun the native [math tests](tests/test_math.cpp) and RTC driver tests, use a
Visual Studio Developer PowerShell from this directory (all outputs go outside Dropbox):

```powershell
$testDir = 'C:\Users\balde\tmp\baldsense-esphome\tests'
New-Item -ItemType Directory -Force $testDir | Out-Null
cl /nologo /EHsc /std:c++17 /W4 tests/test_math.cpp "/Fo$testDir/test_math.obj" "/Fe$testDir/test_math.exe"
if ($LASTEXITCODE -eq 0) { & "$testDir/test_math.exe" }
cl /nologo /EHsc /std:c++17 /W4 /Itests/stubs tests/test_rtc.cpp "/Fo$testDir/test_rtc.obj" "/Fe$testDir/test_rtc.exe"
if ($LASTEXITCODE -eq 0) { & "$testDir/test_rtc.exe" }
cl /nologo /EHsc /std:c++17 /W4 /D_CRT_SECURE_NO_WARNINGS tests/test_cycle.cpp "/Fo$testDir/test_cycle.obj" "/Fe$testDir/test_cycle.exe"
if ($LASTEXITCODE -eq 0) { & "$testDir/test_cycle.exe" }
```

Tests cover leap days, century handling, invalid BCD, 12 AM/PM, UTC calendar
round trips, signed RTC temperature, darkness, saturation and RGB conversion.
The [RTC driver tests](tests/test_rtc.cpp) compile the actual driver against
small fake ESPHome/I2C interfaces to check oscillator-stop rejection, register
write boundaries, alarm preservation, invalid time and bus-error recovery.
Compilation does not establish electrical accuracy or on-device operation.
The cycle tests cover reporting deadlines, reconnects, replay of filtered voltages,
millis rollover, client-name filtering, missing values, CSV quoting, repeated
appends, header mismatch and a previous incomplete row.
After flashing:

- Confirm 8 MB of quad PSRAM and I2C devices `0x39`, `0x44` and `0x68`, with no component errors.
- Compare temperature/humidity against a reference; cover and illuminate the
  APDS9960, move a hand near it, and verify all four gesture events.
- Compare battery/USB voltage against a multimeter with Wi-Fi connected, and
  check insertion/removal of an SD card. USB absence needs battery-powered testing.
- Observe network-time synchronization, then power-cycle without network access
  while keeping the RTC backup supply connected. Confirm correct local time.
- Verify Home Assistant entities, USB logs and a subsequent OTA update.
- On both battery and USB, verify a report followed by GPIO11 LOW, low switched-wing voltage,
  reduced current, timer wake and successful sensor reinitialization.
- With HA stopped (and separately with Wi-Fi unavailable), verify a CSV row after
  timeout, correct RTC timestamp and subsequent sleep. A connected log viewer
  alone must not suppress fallback.
- Repeat without a card, with a full/unmountable card and with an invalid RTC;
  verify an explicit logging failure or `time_valid=0`, and no endless awake loop.
- With the optional USB maintenance mode enabled, verify USB keeps the node
  awake, removing USB starts a fresh cycle, and OTA works while awake.

Battery-cycle, SD fallback and power isolation need bench validation before
unattended battery operation.

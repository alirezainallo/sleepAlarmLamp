## v0.4.2 — flash optimization

Panel source is `web/panel.html`; build automatically generates `src/panel.h` using Python gzip. Raw 21,278 bytes, gzip 7,798 bytes (13,480 bytes saved before linker alignment). Browser decompresses; no filesystem upload needed. Flash layout and OTA key unchanged. Compare actual firmware.bin length with current device otaSpace (strictly smaller). If it still does not fit, serial installation may be necessary. Do not erase or repartition flash for this update. Build and OTA hardware tests pending.

## v0.4.1 - OTA header compilation fix

Use variadic ESP8266WebServer collectHeaders.

## v0.4.0 — Web OTA
Build with `pio run -e esp01`; upload `.pio/build/esp01/firmware.bin` in Settings > Firmware update. The update key is in `src/ota_secret.h`; keep it private and retain it across builds. HTTP is not encrypted: use a trusted isolated network only, never expose to internet. Stop alarms before updating; scheduling pauses during upload, manual output remains until reboot and starts OFF afterward. Firmware-only update preserves LittleFS if flash layout remains identical. No rollback guarantee. Check displayed flash size and OTA limit before installation; 1 MB flash may not fit two firmware images. Test serial installation and a complete OTA update before mounting permanently. Keep physical recovery access. POST `/api/ota` accepts one multipart firmware file with `X-OTA-Key` and `X-OTA-Size` (exact file bytes). GET `/api/state` adds `otaSpace` and `flashBytes`. Do not upload filesystem images. Build and hardware tests pending.

# sleepAlarmLamp v0.4.2
ESP-01 / ESP8266, PlatformIO, Arduino. Prototype; not hardware-tested or compiled in the delivery environment.

## Start
1. Confirm 1 MB flash, active-low 3.3 V-compatible PWM MOSFET input, common ground (unless isolated), GPIO2 pull-up, and stable 3.3 V supply. Test without a lamp first. Boot/programming can cause output glitches; do not assume fail-safe operation. Never apply 12 V to ESP pins.
2. Open this directory in PlatformIO. Run `pio run`, then `pio run -t upload` using your ESP-01 programmer. Boot normally after upload (GPIO0 high).
3. Connect to `sleepAlarm-<chip-id>` using `sleepalarm123`, open http://192.168.4.1/ . Configure Wi-Fi and NTP. The LAN IP appears in the panel. Choose Tehran or another fixed time zone in Settings. Existing stored offsets are preserved. If no internet, set clock from phone.
4. Test steady 10% for 5 seconds, then fade and blink. Use a PWM-compatible 12 V lamp. Avoid blink mode for photosensitive users.

## Limitations
Prototype on trusted isolated network only: no HTTP authentication/TLS, AP remains active with a shared default password, Wi-Fi credentials stored in flash. Do not expose to internet. One-shot alarms, max 8 including completed alarms; delete old entries. No automatic DST, RTC or offline clock retention across power loss. NTP/manual clock needed after reset. Alarms more than 5 minutes overdue are marked processed, not fired. Simultaneous alarms are serialized; a held alarm blocks others. Active alarm does not resume after reboot. Storage errors may leave in-memory changes. LittleFS must mount successfully; if it does not, initialize/format filesystem separately (erases stored data). No actual Git remote created.

## Git
`git init`, `git add .`, `git commit -m "Initial alarm prototype"`, `git tag v0.2.4`.

### Automatic time synchronization
On Wi-Fi connection/reconnection the firmware requests NTP without waiting. Advanced clock settings allow 1–1440 minute intervals (default 30). Failed requests retry every minute. Clock continues offline while powered; after power loss NTP or manual time is required. Existing alarm late grace period remains 5 minutes.


### DNS settings (v0.2.2)
`POST /api/wifi` accepts `dnsMode` (`auto` or `manual`), `dns1`, `dns2` (IPv4 addresses). Omitted fields retain saved values, including password. Example: `{"dnsMode":"manual","dns1":"8.8.8.8","dns2":"8.8.4.4"}`. Saving reconnects the station; DHCP still supplies IP and gateway. `GET /api/state` reports configured fields and `activeDns1`, `activeDns2`. Use automatic mode to restore DHCP DNS. Public DNS may be blocked by the network.

### Clock display (v0.2.4)
`GET /api/state` adds `epochMs` (UTC Unix milliseconds); `epoch` remains compatible. UI polls every 5 seconds with a 3-second timeout, uses monotonic elapsed time and hides the clock on failed polling. NTP presets are UI-only; custom hostnames and IPs use the existing settings API. Server availability is not guaranteed.


## Output polarity (v0.2.4)
Default: Active HIGH. Existing configs without activeHigh use this default. GPIO2 remains HIGH during hardware boot; an active-high lamp may turn on before setup. Use hardware gating if this is unacceptable. Settings > Light output changes polarity and saves it in LittleFS. POST /api/output with {"activeHigh":true} (or false). GET /api/state includes activeHigh. Changes are rejected while an alarm is running.


## v0.3.0 — room light
- Light and Alarms tabs, Settings gear. Manual light starts OFF after reboot (RAM only).
- POST `/api/light` with `{"on":true}` or `{"on":false}`; returns 409 during an alarm. Stop the alarm first.
- GET `/api/state` adds `manualOn`, `lightPercent`, `alarmWasOn`.
- Alarm snapshots manual state; if ON, uses full-brightness blink with configured interval, duration/hold and count. Stop or automatic completion restores snapshot. Idle stop is a no-op.
- Static output uses digital levels; intermediate PWM is updated only when duty changes. Hardware flicker not yet verified.

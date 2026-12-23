## v0.4.2 — compressed web panel

- Store gzip UI in PROGMEM; serve with Content-Encoding and explicit binary length.
- Automatically regenerate panel at build; keep editable HTML source.
- Preserve flash layout, OTA limits, key and existing features.

## v0.4.1 - OTA header compilation fix

- Pass OTA header names directly to collectHeaders for ESP8266WebServer compatibility.

## v0.4.0 — Web OTA
Build with `pio run -e esp01`; upload `.pio/build/esp01/firmware.bin` in Settings > Firmware update. The update key is in `src/ota_secret.h`; keep it private and retain it across builds. HTTP is not encrypted: use a trusted isolated network only, never expose to internet. Stop alarms before updating; scheduling pauses during upload, manual output remains until reboot and starts OFF afterward. Firmware-only update preserves LittleFS if flash layout remains identical. No rollback guarantee. Check displayed flash size and OTA limit before installation; 1 MB flash may not fit two firmware images. Test serial installation and a complete OTA update before mounting permanently. Keep physical recovery access. POST `/api/ota` accepts one multipart firmware file with `X-OTA-Key` and `X-OTA-Size` (exact file bytes). GET `/api/state` adds `otaSpace` and `flashBytes`. Do not upload filesystem images. Build and hardware tests pending.

## v0.3.2 — dismissible notifications
- UI toast with manual close, 5-second success and 10-second error timeout; new messages reset the timer. No alarm or firmware logic changes.

## v0.3.1 — alarm form fix
- Normalize missing or invalid advanced alarm values to safe UI defaults before submission; keep server validation and scheduling checks.


## v0.3.0 — room light
- Light and Alarms tabs, Settings gear. Manual light starts OFF after reboot (RAM only).
- POST `/api/light` with `{"on":true}` or `{"on":false}`; returns 409 during an alarm. Stop the alarm first.
- GET `/api/state` adds `manualOn`, `lightPercent`, `alarmWasOn`.
- Alarm snapshots manual state; if ON, uses full-brightness blink with configured interval, duration/hold and count. Stop or automatic completion restores snapshot. Idle stop is a no-op.
- Static output uses digital levels; intermediate PWM is updated only when duty changes. Hardware flicker not yet verified.

## 0.2.4
- Configurable output polarity, default Active HIGH; persisted in LittleFS.
- Initialize output after loading configuration; GPIO2 boot limitation remains.

## 0.2.3
- Add NTP presets and manual hostname/IP selection.
- Add millisecond clock reference, monotonic browser clock, bounded polling and offline clock hiding.

## 0.2.2
- Add automatic/manual DNS settings, live resolver addresses and persistent configuration.
- Reapply manual DNS after DHCP and request NTP again.
- Preserve Wi-Fi password when editing DNS.

# v0.2.1
- Request asynchronous NTP on Wi-Fi connection/reconnection, retry after 60 seconds, and resync at configurable intervals.
- Show last successful NTP sync and add manual sync request.

# Changelog

## 0.2.0
- Redesign mobile alarm panel with simple scheduling, optional advanced effects, separate settings, Tehran time zone preset and alarm preview. REST API unchanged.

## 0.1.1
- Fix ESP8266 FS namespace collision by renaming the storage flag to `fsReady`.

## 0.1.0
- Initial Wi-Fi, web panel, NTP, persistent one-shot alarms and PWM effects.

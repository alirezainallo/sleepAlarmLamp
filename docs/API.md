## v0.4.0 — Web OTA
Build with `pio run -e esp01`; upload `.pio/build/esp01/firmware.bin` in Settings > Firmware update. The update key is in `src/ota_secret.h`; keep it private and retain it across builds. HTTP is not encrypted: use a trusted isolated network only, never expose to internet. Stop alarms before updating; scheduling pauses during upload, manual output remains until reboot and starts OFF afterward. Firmware-only update preserves LittleFS if flash layout remains identical. No rollback guarantee. Check displayed flash size and OTA limit before installation; 1 MB flash may not fit two firmware images. Test serial installation and a complete OTA update before mounting permanently. Keep physical recovery access. POST `/api/ota` accepts one multipart firmware file with `X-OTA-Key` and `X-OTA-Size` (exact file bytes). GET `/api/state` adds `otaSpace` and `flashBytes`. Do not upload filesystem images. Build and hardware tests pending.

# REST API v0.2.4
Base: http://192.168.4.1 or device LAN IP. JSON request bodies, Content-Type: application/json. No authentication in this prototype; trusted network only. All timestamps are UTC Unix seconds. Offset is display-only.

| Method | Path | Body / behavior |
|---|---|---|
| GET | /api/state | Clock epoch, valid, version, running, active index, IPs, storage, SSID, NTP, offsetMinutes, alarms (no password) |
| POST | /api/time | {"epoch":1797796800} manual clock; NTP may subsequently override |
| POST | /api/settings | {"ntp":"pool.ntp.org","offsetMinutes":60} persist and restart NTP |
| POST | /api/wifi | {"ssid":"MyWiFi","password":"example"} persist and reconnect |
| POST | /api/alarms | See example below; returns 201 |
| DELETE | /api/alarms?index=0 | Delete by current array index; blocked while running |
| POST | /api/stop | {} stops active output |

## Alarm example
```json
{"delaySeconds":18000,"mode":"fade","intensity":80,"duration":600,"intervalMs":1000,"count":0,"hold":true}
```
Alternatively replace delaySeconds with `at` (future UTC epoch). Delay 1–604800 seconds. Modes fade, blink, steady. Intensity 1–100%, duration 1–86400 seconds, intervalMs 500–60000 per ON or OFF phase, count 0–10000 complete blink cycles. With hold true, fade reaches maximum and stays on, steady stays on, blink continues until stopped or count reached. With hold false, duration is total runtime (fade switches off at end). Blink stops at whichever limit comes first. Alarm starts at scheduled time, not before. Max 8 entries. Edit by delete and recreate. Responses: 200/201 success, 400 invalid input, 404 missing, 409 conflict, 500 storage error. Error body: {"error":"message"}.

## NTP synchronization
POST /api/settings accepts optional `ntpIntervalMinutes` (integer 1–1440, default 30; omitted retains existing value). POST /api/time/sync with {} queues a sync (202, not confirmation of success). GET /api/state adds `ntpIntervalMinutes`, `lastNtpSync` (UTC epoch, 0 until successful NTP since boot), `ntpPending`. Retry every 60 seconds while connected if no NTP callback. Manual clock changes do not count as NTP success.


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

# REST API v0.1.0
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

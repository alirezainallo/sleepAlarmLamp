# sleepAlarmLamp v0.2.1
ESP-01 / ESP8266, PlatformIO, Arduino. Prototype; not hardware-tested or compiled in the delivery environment.

## Start
1. Confirm 1 MB flash, active-low 3.3 V-compatible PWM MOSFET input, common ground (unless isolated), GPIO2 pull-up, and stable 3.3 V supply. Test without a lamp first. Boot/programming can cause output glitches; do not assume fail-safe operation. Never apply 12 V to ESP pins.
2. Open this directory in PlatformIO. Run `pio run`, then `pio run -t upload` using your ESP-01 programmer. Boot normally after upload (GPIO0 high).
3. Connect to `sleepAlarm-<chip-id>` using `sleepalarm123`, open http://192.168.4.1/ . Configure Wi-Fi and NTP. The LAN IP appears in the panel. Choose Tehran or another fixed time zone in Settings. Existing stored offsets are preserved. If no internet, set clock from phone.
4. Test steady 10% for 5 seconds, then fade and blink. Use a PWM-compatible 12 V lamp. Avoid blink mode for photosensitive users.

## Limitations
Prototype on trusted isolated network only: no HTTP authentication/TLS, AP remains active with a shared default password, Wi-Fi credentials stored in flash. Do not expose to internet. One-shot alarms, max 8 including completed alarms; delete old entries. No automatic DST, RTC or offline clock retention across power loss. NTP/manual clock needed after reset. Alarms more than 5 minutes overdue are marked processed, not fired. Simultaneous alarms are serialized; a held alarm blocks others. Active alarm does not resume after reboot. Storage errors may leave in-memory changes. LittleFS must mount successfully; if it does not, initialize/format filesystem separately (erases stored data). No actual Git remote created.

## Git
`git init`, `git add .`, `git commit -m "Initial alarm prototype"`, `git tag v0.2.1`.

### Automatic time synchronization
On Wi-Fi connection/reconnection the firmware requests NTP without waiting. Advanced clock settings allow 1–1440 minute intervals (default 30). Failed requests retry every minute. Clock continues offline while powered; after power loss NTP or manual time is required. Existing alarm late grace period remains 5 minutes.

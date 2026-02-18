# Troubleshooting

## ESP32 Won't Connect to Wi-Fi

**Symptoms:** Serial Monitor shows dots forever, then `WiFi FAILED`.

**Checks:**
1. Verify `WIFI_SSID` and `WIFI_PASSWORD` in `config.h` are correct (case-sensitive).
2. Confirm your router is broadcasting 2.4 GHz – ESP32 does not support 5 GHz.
3. Move the ESP32 closer to the router to rule out signal issues.
4. Try a simpler SSID without special characters temporarily.
5. After fixing config, re-upload the firmware (the ESP32 does not read config at runtime from a file; it's compiled in).

---

## MQTT Connection Fails

**Symptoms:** Serial Monitor shows `Connecting MQTT... failed rc=-2` (or other negative codes).

**rc codes:**
| Code | Meaning                        |
|------|--------------------------------|
| -4   | Connection timeout             |
| -3   | Connection lost                |
| -2   | Connect failed (wrong host/port) |
| -1   | Disconnected                   |
| 5    | Unauthorized (bad credentials) |

**Checks:**
1. Verify `MQTT_SERVER` is the correct IP of your Home Assistant / broker machine.
2. Confirm port `1883` is open and the Mosquitto add-on is running.
3. Check `MQTT_USER` and `MQTT_PASSWORD` match the Mosquitto add-on configuration.
4. Try pinging the broker from another device on the same network.
5. Use MQTT Explorer to verify the broker is reachable.

---

## Lock Doesn't Move When Home Assistant Sends Commands

**Symptoms:** HA lock entity changes state but relay doesn't click.

**Checks:**
1. Open Serial Monitor and watch for `MQTT [home/door/lock/cmd]:` messages.
   - If you see the message but relay doesn't move → relay or wiring issue.
   - If you don't see the message → MQTT subscription issue.
2. Verify topics in `config.h` match `configuration.yaml` exactly (case-sensitive).
3. Use MQTT Explorer to manually publish `LOCK` or `UNLOCK` to `home/door/lock/cmd` and watch Serial Monitor.
4. Check relay wiring: IN → GPIO5, VCC → 5V, GND → GND.
5. Measure voltage on relay IN pin with a multimeter – should toggle between ~0V and ~3.3V.

---

## RFID Not Detected

**Symptoms:** Serial Monitor shows `RFID NOT detected!` at boot, or cards are never read.

**Checks:**
1. Verify all six MFRC522 wires (SDA/GPIO4, SCK/GPIO14, MOSI/GPIO13, MISO/GPIO12, RST/GPIO2, 3.3V, GND).
2. Confirm you are using **3.3V**, not 5V – 5V will damage the MFRC522.
3. Try re-seating all connections.
4. Test with a different MFRC522 module if available.
5. Check SPI pins are not conflicting with other peripherals.

---

## Relay Clicks But Door Doesn't Lock/Unlock

**Symptoms:** Relay audibly clicks but the door solenoid doesn't move.

**Checks:**
1. Verify 12V is reaching the relay COM terminal.
2. Check the NO/NC wiring – if the door is already in the energized position, try swapping to the NC terminal.
3. Measure voltage across the door lock terminals with a multimeter when the relay activates.
4. Check the door lock's power rating – it may require more current than your PSU provides.

---

## Telegram Bot Doesn't Respond

**Symptoms:** Sending `/status` to the bot gets no reply.

**Checks:**
1. Verify `BOT_TOKEN` is correct (no extra spaces).
2. Verify `CHAT_ID` matches your actual Telegram chat ID (it must be a string in `config.h`).
3. Confirm ESP32 has internet access (ping `api.telegram.org` from another device).
4. The bot must have received at least one message from you before `getUpdates` will return your chat ID.
5. Check Serial Monitor for `Telegram failed, retrying` messages.

---

## Alexa Doesn't Control the Lock

**Symptoms:** Asking Alexa to lock/unlock the door gets "I couldn't reach your device".

**Checks:**
1. Verify `APP_KEY`, `APP_SECRET`, and `DEVICE_ID` in `config.h` match your Sinric Pro dashboard exactly.
2. Ensure the ESP32 is connected to Wi-Fi (Sinric Pro requires internet).
3. In the Sinric Pro dashboard, check if the device shows as **Online**.
4. Re-link the Sinric Pro skill in the Alexa app if needed.
5. Check Serial Monitor for `Alexa connected` at boot.

---

## OTA Update Fails

**Symptoms:** Arduino IDE OTA upload fails or times out.

**Checks:**
1. Verify `ArduinoOTA.setPassword()` in the sketch matches what you enter in the IDE.
2. Ensure ESP32 and your PC are on the same network.
3. Check firewall settings – OTA uses UDP port 3232 and TCP port 8266.
4. Try a regular USB upload first to confirm the firmware compiles correctly.

---

## Getting Debug Output

Always check the Serial Monitor at **115200 baud** first. The firmware logs:

- Every RFID scan result (authorized / blocked / unauthorized + UID)
- Every MQTT message received
- Every Telegram message received
- Every lock/unlock action with source
- All error conditions

If you need to capture a long session, most serial terminals (e.g., Arduino IDE, PuTTY) support saving output to a file.

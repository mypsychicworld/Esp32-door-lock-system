# Smart Door Lock – RFID + Telegram + Alexa + MQTT (+ Optional Face Recognition)

ESP32-based smart door lock that supports:

- RFID card/fob access
- Telegram bot commands
- Alexa voice via Sinric Pro
- MQTT + Home Assistant lock entity
- Optional face unlock using Frigate + Double-Take

This repo is designed so you can recreate the project end-to-end without any of the author's private keys or passwords. You will generate your own credentials and place them in a local `config.h` that is **never** committed.

---

## 1. Features

- Multi-factor access: RFID, Telegram, Alexa, Home Assistant.
- Real-time notifications via Telegram (lock/unlock, blocked, unauthorized).
- Redundant control paths (any method can operate the lock independently).
- Fail-safe relay: door defaults to locked on power loss.
- Activity logging to MQTT (`home/door/event`) for dashboards and history.
- Optional face-recognition unlock using Frigate + Double-Take + a camera.

---

## 2. Hardware you need

See `docs/hardware.md` for the full table with example parts and wiring.

**Core pieces:**

- ESP32 Dev Module
- MFRC522 RFID reader + RFID cards/fobs
- 12 V door lock (solenoid or motorized) + relay module
- 12 V power supply (2 A or higher)
- USB cable for ESP32
- Breadboard + jumper wires
- Wi-Fi network (2.4 GHz)
- (Optional) IP camera + a small PC/server for Home Assistant and Frigate

---

## 3. System architecture (what talks to what)

High-level flow:

- RFID card → ESP32 → relay → door.
- Telegram → ESP32 → relay → door.
- Alexa (Sinric Pro) → ESP32 → relay → door.
- (Optional) Camera → Frigate → Double-Take → Home Assistant → MQTT → ESP32 → relay.

See `docs/architecture.md` for diagrams and all communication flows.

---

## 4. How to use this repo

### 4.1 Clone the repo

```bash
git clone https://github.com/YOUR_GITHUB_USERNAME/smart-door-lock-rfid-telegram-alexa.git
cd smart-door-lock-rfid-telegram-alexa
```

### 4.2 Create your private config

```bash
cd firmware
cp config_example.h config.h
```

Edit `config.h` and fill in:

- Your Wi-Fi SSID and password.
- Your MQTT broker IP, username, password.
- Your Telegram bot token and chat ID.
- Your Sinric Pro app key, secret, and lock device ID.

`config.h` is ignored by git so your real keys never go to GitHub.

### 4.3 Edit RFID users

Open `firmware/src/smart_lock.ino` and update the `users[]` array with your own card UIDs and names.

Example:

```cpp
User users[] = {
  { "Owner", "YOUR_CARD_UID_HEX", true },
  { "Partner", "ANOTHER_CARD_UID", true }
};
```

---

## 5. Firmware setup (ESP32)

Follow these steps on your development machine:

1. Install Arduino IDE 2.x.
2. Add ESP32 board support (Boards Manager → search `esp32`).
3. Install libraries (Library Manager): `PubSubClient`, `SinricPro`, `MFRC522`, `UniversalTelegramBot`, `ArduinoJson`.
4. Open `firmware/src/smart_lock.ino` in Arduino IDE.
5. Ensure `config.h` is next to it in the firmware folder.
6. In **Tools**:
   - Board: `ESP32 Dev Module`
   - Flash size: `4MB`
   - Upload speed: `115200`
   - Port: the COM/tty where your ESP32 appears.
7. Click **Upload**.
8. Open Serial Monitor at 115200 baud; you should see Wi-Fi connect, MQTT connect, and `SYSTEM READY`.

---

## 6. Wiring

See `docs/hardware.md` for full tables. Summary:

**MFRC522 → ESP32:**

| MFRC522 | ESP32  |
|---------|--------|
| SDA     | GPIO4  |
| SCK     | GPIO14 |
| MOSI    | GPIO13 |
| MISO    | GPIO12 |
| RST     | GPIO2  |
| 3.3V    | 3.3V   |
| GND     | GND    |

**Relay → ESP32:**

| Relay | ESP32 |
|-------|-------|
| IN    | GPIO5 |
| VCC   | 5V    |
| GND   | GND   |

**Relay → lock + 12 V PSU:**

- COM → +12 V
- NO → lock +
- Lock – → PSU –

When GPIO5 is HIGH, relay energizes and the lock is powered (door locked). When LOW, power is removed and the lock releases (door unlocked).

---

## 7. Home Assistant + MQTT

For full walkthrough, see `docs/home_assistant.md`.

In short:

1. Install Home Assistant OS on a PC or VM.
2. Install the Mosquitto broker add-on.
3. Add the MQTT integration in HA.
4. Add a lock entity and event sensor in `configuration.yaml`:

```yaml
mqtt:
  lock:
    - name: "Front Door Lock"
      unique_id: "esp32_front_door_lock"
      command_topic: "home/door/lock/cmd"
      state_topic: "home/door/lock/state"
      payload_lock: "LOCK"
      payload_unlock: "UNLOCK"
      state_locked: "LOCKED"
      state_unlocked: "UNLOCKED"
      optimistic: false
      retain: true

  sensor:
    - name: "Door Last Event"
      unique_id: "door_last_event"
      state_topic: "home/door/event"
```

Restart Home Assistant and verify `lock.front_door_lock` appears and changing it sends commands to your ESP32 (check Serial Monitor).

---

## 8. Telegram bot

Steps (described in more detail in `docs/home_assistant.md`):

1. In Telegram, talk to `@BotFather` and create a new bot.
2. Copy the bot token into `BOT_TOKEN` in `config.h`.
3. Get your chat ID (e.g., by sending a message and using a small script/bot tool) and set `CHAT_ID`.
4. Upload the firmware again.

Bot commands supported:

| Command       | What it does                                |
|---------------|---------------------------------------------|
| `/lock`       | Lock the door                               |
| `/unlock`     | Unlock the door                             |
| `/status`     | Print Wi-Fi, MQTT, RFID, state, uptime      |
| `/block X`    | Disable user X (by name or UID)             |
| `/allow X`    | Enable user X (by name or UID)              |

Only the configured `CHAT_ID` is allowed to control the lock.

---

## 9. Alexa (Sinric Pro)

1. Create a free account on [Sinric Pro](https://sinric.pro).
2. Create a new **Lock** device, note its device ID.
3. Copy your Sinric Pro app key and secret.
4. Put `APP_KEY`, `APP_SECRET`, `DEVICE_ID` into `config.h`.
5. Re-upload firmware.

Now you can say: *"Alexa, lock the door"* or *"Alexa, unlock the door"* and Sinric will invoke `onAlexaLockStateChange` on the ESP32.

---

## 10. Optional: Face recognition unlock

See `docs/face_recognition.md` and `docs/automations.md` for the full walkthrough.

High-level:

1. Install Frigate add-on in Home Assistant.
2. Point Frigate at your RTSP camera.
3. Create a `door_zone` in front of your door in the Frigate UI.
4. Install Double-Take add-on and a face engine (e.g., DeepStack).
5. Upload 15–30 photos of your face as the "owner" person.
6. Create an automation in Home Assistant – see `docs/automations.md`.

---

## 11. Troubleshooting

See `docs/troubleshooting.md` for a full list of common issues.

Quick reference:

- **ESP32 won't connect to Wi-Fi** → check SSID/password and signal.
- **MQTT connection fails** → verify broker IP, port, and credentials.
- **Lock doesn't move when HA sends commands** → verify topics and relay wiring.
- **RFID not detected** → check MFRC522 wiring and 3.3 V supply.

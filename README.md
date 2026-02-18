# Smart Door Lock – RFID + Telegram + Alexa + MQTT & Face Recognition

Complete Build Guide — Multi-factor smart door lock based on ESP32, RFID, Telegram, Alexa (Sinric Pro), MQTT, Home Assistant, Frigate, Double-Take, and DeepStack.

> **All Wi-Fi names, IPs, usernames, and passwords in this manual are examples. You must use your own values and keep real secrets out of Git.**

---

## Table of Contents

1. [What You'll Build](#1-what-youll-build)
2. [Repository Layout](#2-repository-layout)
3. [Hardware](#3-hardware)
4. [System Architecture](#4-system-architecture)
5. [Wiring & Hardware Assembly](#5-wiring--hardware-assembly)
6. [Firmware: ESP32 Smart Lock](#6-firmware-esp32-smart-lock)
7. [Home Assistant + MQTT Integration](#7-home-assistant--mqtt-integration)
8. [Telegram Bot Control](#8-telegram-bot-control)
9. [Alexa (Sinric Pro) Integration](#9-alexa-sinric-pro-integration)
10. [Face Recognition Module (Optional)](#10-face-recognition-module-optional)
11. [Testing Checklist](#11-testing-checklist)
12. [Troubleshooting](#12-troubleshooting)
13. [Security Best Practices](#13-security-best-practices)
14. [Future Enhancements](#14-future-enhancements)
15. [Credits & License](#15-credits--license)
16. [Getting Help](#16-getting-help)

---

## 1. What You'll Build

You will build a system where a door lock can be controlled by:

- RFID card or fob
- Telegram bot commands
- Alexa voice (via Sinric Pro)
- Home Assistant dashboard and automations
- Optional: Face recognition at the door via Frigate + Double-Take + DeepStack

Lock control is handled by an ESP32 with an RFID reader and relay. Home Assistant and the face stack run on a separate machine on your network.

**Key Properties**

- Multi-factor access (RFID, Telegram, Alexa, HA, face)
- MQTT-based communication between services
- Fail-safe relay (door defaults to locked on power loss)
- Real-time notifications via Telegram
- CPU-based AI detection (no GPU required)
- Zone-based face detection (only triggers near door)

---

## 2. Repository Layout

```
.
├─ README.md                      # This manual
├─ firmware/                      # ESP32 lock controller
│  ├─ src/
│  │  └─ smart_lock.ino          # Main firmware (no secrets)
│  └─ config_example.h           # Template for your secrets (copy → config.h)
├─ face-recognition/             # Optional face-unlock module
│  ├─ README.md
│  ├─ frigate/
│  │  └─ config.example.yml      # Example Frigate config
│  ├─ double-take/
│  │  └─ config.example.yml      # Example Double-Take config
│  ├─ deepstack/
│  │  └─ docker-run-example.sh   # Example DeepStack Docker command
│  └─ home-assistant/
│     └─ automation.face_unlock.example.yaml
└─ .gitignore
```

`.gitignore` contains `firmware/config.h` so your real credentials are never committed.

---

## 3. Hardware

### 3.1 Required Hardware

| Item | Example Model | Purpose | Approx. Cost |
|------|--------------|---------|-------------|
| ESP32 dev board | ESP32-WROOM-32 | Lock controller | $8 CAD |
| RFID reader | MFRC522 | Read cards/fobs | $5 CAD |
| RFID cards / fobs | 13.56 MHz | Access tokens | $10 CAD |
| Relay module | 12 V / 10 A | Switch lock power | $5 CAD |
| Door lock | 12 V solenoid | Physical locking | $50 CAD |
| Power supply | 12 V, ≥ 2 A | Lock + relay power | $15 CAD |
| USB cable | Micro-USB/USB-C | ESP32 power & flash | $3 CAD |
| Breadboard + wires | Generic | Prototyping | $8 CAD |
| Optional IP camera | RTSP-capable cam | Face recognition | $80 CAD |
| PC / mini-PC / NAS | Any x86/ARM | Runs HA + Frigate | Variable |

**Total Hardware Cost (without camera/PC): ~$105 CAD**

### 3.2 Network Prerequisites

- 2.4 GHz Wi-Fi network (ESP32 compatible)
- A machine on the same LAN to run:
  - Home Assistant OS or Container
  - Mosquitto MQTT broker
  - Frigate + Double-Take + DeepStack (for face module)

---

## 4. System Architecture

### 4.1 Overview

```
┌─────────────────────────────────────────────────────────────┐
│                       WiFi Network                          │
│  (2.4 GHz, IP range 192.168.1.x)                           │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│  [IP Camera]               [PC with HA OS]                  │
│  192.168.1.138              192.168.1.148                   │
│  • RTSP stream              • Home Assistant                │
│  • ONVIF                    • Mosquitto broker              │
│                             • Frigate add-on               │
│                             • Double-Take                  │
│                                                             │
│  [ESP32 Smart Lock]                                         │
│  192.168.1.x (DHCP)                                         │
│  • MQTT client                                             │
│  • RFID reader                                             │
│  • Telegram bot client                                     │
│  • Relay control                                           │
│                                                             │
└─────────────────────────────────────────────────────────────┘
             ↓ 12V DC (physical connection)
       [12V Relay] ← [ESP32 GPIO5]
             ↓
    [Door Lock Solenoid/Motor]
```

### 4.2 Component Roles

**ESP32 Smart Lock:**
- Listens: `home/door/lock/cmd` (payloads `LOCK` / `UNLOCK`)
- Publishes state: `home/door/lock/state` (`LOCKED` / `UNLOCKED`)
- Publishes events: `home/door/event` (who/what caused action)
- Talks to RFID reader, Telegram bot, Sinric Pro (Alexa), and MQTT

**Home Assistant:**
- Exposes `lock.front_door_lock` bound to MQTT topics
- Hosts automations (including face-unlock and notifications)

**Optional Face Module:**
- **Frigate**: detects people in a `door_zone` in camera feed
- **Double-Take**: calls DeepStack, matches faces, exposes sensors in HA
- **HA automation**: when person is recognized with high confidence, publish `UNLOCK` to MQTT

### 4.3 Communication Flows

**Flow 1: Face Recognition Unlock**
```
Camera captures person → Frigate detects in door_zone →
Double-Take recognizes face → Publishes to MQTT →
HA automation triggers if confidence > 60% →
MQTT publishes UNLOCK → ESP32 receives → Relay activates
```

**Flow 2: RFID Unlock**
```
Card tap → RFID reader → ESP32 matches UID →
Relay activates → Publishes to MQTT state topic →
HA lock entity updates
```

**Flow 3: Telegram Unlock**
```
Send /unlock to Telegram → ESP32 receives →
Relay activates → Sends confirmation message
```

**Flow 4: Alexa Unlock**
```
"Alexa, unlock the door" → Sinric Pro receives →
ESP32 callback triggers → Relay activates
```

---

## 5. Wiring & Hardware Assembly

### 5.1 ESP32 ↔ RFID (MFRC522)

| RFID Pin | ESP32 Pin | Purpose |
|----------|-----------|---------|
| SDA | GPIO 4 | Chip select |
| SCK | GPIO 14 | SPI clock |
| MOSI | GPIO 13 | SPI data out |
| MISO | GPIO 12 | SPI data in |
| RST | GPIO 2 | Reset |
| 3.3V | 3.3V | Power |
| GND | GND | Ground |

### 5.2 ESP32 ↔ Relay ↔ Lock

**Relay Module → ESP32:**

| Relay Pin | ESP32 Pin | Purpose |
|-----------|-----------|---------|
| IN | GPIO 5 | Control signal |
| VCC | 5V | Relay power |
| GND | GND | Ground |

**Relay → 12 V Lock + PSU:**

| Relay Contact | Wire | Destination |
|---------------|------|-------------|
| COM (common) | Red | 12V PSU (+) |
| NO (normally open) | — | Lock (+) |
| Lock (–) | Black | 12V PSU (–) |

**Relay Logic:**
- GPIO5 **HIGH** → relay energizes → 12V applied to lock → door **LOCKED**
- GPIO5 **LOW** → relay off → 12V removed → door **UNLOCKED**

> **CRITICAL:** All grounds (ESP32 GND, relay GND, PSU negative) must be tied together.

### 5.3 Power Supply

- ESP32 + RFID + Relay coil: Powered via USB (5V)
- Door lock mechanism: Separate 12V power supply (2A minimum)
- Ground: All grounds connected together (USB ground, 12V PSU ground, ESP32)

---

## 6. Firmware: ESP32 Smart Lock

### 6.1 Config Template

Copy `firmware/config_example.h` to `firmware/config.h` and fill in your values.

See `firmware/config_example.h` for all required fields.

### 6.2 Required Arduino Libraries

Install via Arduino IDE Library Manager:

| Library | Author |
|---------|--------|
| PubSubClient | Nick O'Leary |
| SinricPro | Sinric |
| MFRC522 | GithubCommunity |
| UniversalTelegramBot | Brian Lough |
| ArduinoJson | Benoit Blanchon |
| WiFi | Built-in with ESP32 |
| ArduinoOTA | Built-in with ESP32 |

### 6.3 Flashing the Firmware

1. Install **Arduino IDE 2.x**
2. Add ESP32 board support:
   - File → Preferences → Additional Boards URLs → add:
     ```
     https://dl.espressif.com/dl/package_esp32_index.json
     ```
   - Tools → Board → Boards Manager → search "esp32" → install
3. Install required libraries (see 6.2)
4. In your repo:
   ```bash
   cd firmware
   cp config_example.h config.h
   # Edit config.h with your values
   ```
5. Open `firmware/src/smart_lock.ino` in Arduino IDE
6. Configure **Tools**:
   - Board: `ESP32 Dev Module`
   - Flash size: `4MB`
   - Partition scheme: `Default 4MB with spiffs`
   - Upload speed: `115200`
   - Port: your ESP32 port (`COMx` or `/dev/ttyUSBx`)
7. Click **Upload**
8. Open Serial Monitor (115200 baud). You should see:
   - Wi-Fi connect + IP
   - MQTT connect
   - RFID status
   - `SYSTEM READY`

### 6.4 RFID User Table

Edit the `users[]` array in `smart_lock.ino`:

```cpp
User users[] = {
  { "Owner",   "YOUR_CARD_UID_HEX", true },
  { "Partner", "ANOTHER_UID_HEX",   true },
  { "Guest",   "GUEST_UID_HEX",     true }
};
```

To find your card UID: tap it and read the hex value from Serial Monitor.

---

## 7. Home Assistant + MQTT Integration

### 7.1 Install Home Assistant & Mosquitto

1. Install Home Assistant OS or Container on your PC/NAS
2. From HA UI: **Settings → Add-ons → Add-on Store**
3. Install the **Mosquitto broker** add-on
4. Configure a username/password in Mosquitto (or allow anonymous for testing)
5. Start the add-on and enable **Start on boot** and **Watchdog**

### 7.2 MQTT Integration

1. **Settings → Devices & Services → + Add integration → MQTT → Submit**
2. HA should auto-detect Mosquitto

### 7.3 Create Lock Entity

Open `/config/configuration.yaml` (via **File Editor** add-on) and add:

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

Save, check configuration, and restart Home Assistant.

### 7.4 Verify

1. **Developer Tools → States** → search `lock.front_door_lock`
2. Click **More info → Unlock**
3. Watch ESP32 Serial Monitor for the received MQTT command
4. Lock entity should show `UNLOCKED` in HA

---

## 8. Telegram Bot Control

### 8.1 Create a Bot

1. In Telegram, talk to `@BotFather`
2. Create a new bot: `/newbot`
3. Copy the bot token
4. Get your chat ID (use `@userinfobot` or similar)
5. Put both into `BOT_TOKEN` and `CHAT_ID` in `config.h`

### 8.2 Available Commands

| Command | What it does |
|---------|-------------|
| `/lock` | Lock the door |
| `/unlock` | Unlock the door |
| `/status` | Show state, Wi-Fi, IP, RFID, MQTT, uptime |
| `/block <name or UID>` | Disable a specific RFID user |
| `/allow <name or UID>` | Re-enable a specific RFID user |

Only messages from your configured `CHAT_ID` are authorized.

### 8.3 Automatic Notifications

The ESP32 sends Telegram messages for:

- System startup (with component health check)
- Lock/unlock events (with source)
- Blocked user attempts
- Unauthorized RFID cards
- System errors

---

## 9. Alexa (Sinric Pro) Integration

### 9.1 Sinric Pro Setup

1. Create a free account at [Sinric Pro](https://sinric.pro)
2. Create a **Lock** device in the dashboard
3. Copy: App key, App secret, Lock device ID
4. Place them in `APP_KEY`, `APP_SECRET`, `DEVICE_ID` in `config.h`

### 9.2 Link to Alexa

1. Enable the **Sinric Pro** skill in the Alexa app
2. Link your Sinric Pro account
3. **Discover devices**
4. Your lock appears as a lock entity

### 9.3 Voice Commands

- "Alexa, lock the door"
- "Alexa, unlock the door"
- "Alexa, is the door locked?"

---

## 10. Face Recognition Module (Optional)

All configs for this module live under `face-recognition/`. It communicates purely over MQTT and is completely optional.

### 10.1 Component Overview

| Component | Role |
|-----------|------|
| **Frigate** | NVR that detects people in a camera zone, publishes events over MQTT |
| **DeepStack** | Local face recognition API (Docker container) |
| **Double-Take** | Connects Frigate and DeepStack, manages training, exposes matches in HA |
| **Home Assistant** | Runs automation that sends `UNLOCK` over MQTT |
| **ESP32** | Subscribed to `home/door/lock/cmd`, controls relay |

### 10.2 Flow

```
Camera captures person
  → Frigate detects person in door_zone
  → Double-Take grabs snapshot, sends to DeepStack
  → DeepStack returns match + confidence
  → Double-Take updates HA sensor
  → HA automation fires (confidence ≥ 60%)
  → MQTT publishes UNLOCK
  → ESP32 receives → relay activates → door unlocks
```

### 10.3 Frigate Config

See `face-recognition/frigate/config.example.yml` for the complete example. Key settings:

- Point `inputs.path` at your camera's RTSP URL
- Use Frigate's zone editor to draw `door_zone` coordinates
- Set `fps: 10` and `detect.enabled: true`

### 10.4 Double-Take Config

See `face-recognition/double-take/config.example.yml`. Key settings:

- Point `frigate.url` at your Frigate instance
- Point `detectors.deepstack.url` at your DeepStack container
- Set `match.confidence: 0.6` (tune as needed)

### 10.5 DeepStack

Run DeepStack via Docker — see `face-recognition/deepstack/docker-run-example.sh`.

DeepStack exposes the face API on port 80. Point Double-Take's detector URL at this host.

### 10.6 HA Automation

See `face-recognition/home-assistant/automation.face_unlock.example.yaml`.

Copy it to your HA automations, replace `sensor.double_take_owner` with your actual entity, and reload automations.

### 10.7 Training Faces

1. Access Double-Take UI (usually `http://YOUR_HA_IP:3000`)
2. Go to **Recognize → Upload**
3. Create a person (e.g., `owner`)
4. Upload **15–30 clear photos**:
   - Front-facing (5–7 images)
   - Left side (5–7 images)
   - Right side (5–7 images)
   - Different lighting conditions
   - With/without glasses if applicable
5. Each photo: clear face, at least 200px wide, no blur
6. Test by walking in front of the camera

---

## 11. Testing Checklist

### 11.1 RFID

- [ ] Tap authorized card → door toggles
- [ ] MQTT event published to `home/door/event`
- [ ] Telegram notification received
- [ ] HA lock entity updates state
- [ ] Serial Monitor shows `Authorized (Name)`
- [ ] Tap blocked card → no movement, Telegram alert `BLOCKED`
- [ ] Tap unknown card → no movement, Telegram alert `UNAUTHORIZED`

### 11.2 Telegram

- [ ] `/status` → returns current state + connectivity
- [ ] `/unlock` → door unlocks, confirmation received
- [ ] `/lock` → door locks, confirmation received
- [ ] `/block <name>` → user disabled
- [ ] `/allow <name>` → user enabled again
- [ ] Message from unknown chat → `Unauthorized chat` reply

### 11.3 Alexa

- [ ] "Alexa, unlock the door" → door unlocks
- [ ] "Alexa, lock the door" → door locks
- [ ] "Alexa, is the door locked?" → correct state returned
- [ ] Sinric Pro callbacks visible in Serial Monitor
- [ ] HA lock entity stays in sync

### 11.4 Home Assistant

- [ ] `lock.front_door_lock` entity exists
- [ ] Click unlock in HA → door unlocks
- [ ] Click lock in HA → door locks
- [ ] `sensor.door_last_event` shows recent events

### 11.5 Face Recognition (if enabled)

- [ ] Frigate shows camera feed
- [ ] Walk in `door_zone` → person detected
- [ ] Double-Take shows event with snapshot
- [ ] Face matched with confidence score
- [ ] HA sensor updates (`sensor.double_take_owner`)
- [ ] Automation triggers → MQTT `UNLOCK` published
- [ ] Door unlocks
- [ ] Telegram notification received

---

## 12. Troubleshooting

### 12.1 ESP32 Won't Connect to Wi-Fi

**Symptoms:** `WiFi FAILED` or continuous dots

- Double-check `WIFI_SSID` and `WIFI_PASSWORD` in `config.h`
- Ensure network is 2.4 GHz (ESP32 doesn't support 5 GHz)
- Move ESP32 closer to router
- Check router logs for connection attempts

### 12.2 MQTT Connection Failed

**Symptoms:** `Connecting to MQTT... failed, rc=-2`

| rc Code | Meaning |
|---------|---------|
| -4 | Connection timeout |
| -3 | Connection lost |
| -2 | Connect failed (wrong host/port) |
| -1 | Disconnected |
| 5 | Unauthorized (bad credentials) |

- Verify `MQTT_SERVER` is your HA/Mosquitto IP
- Confirm Mosquitto add-on is running
- Check username/password match in both `config.h` and Mosquitto config
- Test MQTT with [MQTT Explorer](https://mqtt-explorer.com/)

### 12.3 Lock Doesn't Respond to HA Commands

- Confirm command and state topics match in both ESP32 and `configuration.yaml`
- Check relay is wired to GPIO5
- Verify relay logic (HIGH = locked, LOW = unlocked)
- Check Serial Monitor for received MQTT messages

### 12.4 RFID Not Reading Cards

- Check RFID wiring (section 5.1)
- Verify MFRC522 version register (should NOT be `0x00` or `0xFF`)
- Ensure 3.3V supply (5V will damage the module)
- Try a known-good 13.56 MHz card

### 12.5 Telegram Not Working

- Verify `BOT_TOKEN` (from `@BotFather`)
- Verify `CHAT_ID` is a numeric string (from `@userinfobot`)
- Check ESP32 has internet access
- API may be rate-limited — wait 1–2 minutes

### 12.6 Frigate Not Detecting People

- Test camera RTSP URL in VLC
- Review Frigate logs: **Settings → Add-ons → Frigate → Logs**
- Verify camera credentials and network access
- CPU detection is slower than GPU — allow extra time

### 12.7 Double-Take Not Recognizing Faces

- Upload more training photos (15–30 per person)
- Use clear, well-lit photos at multiple angles
- Ensure DeepStack container is running and reachable
- Lower confidence threshold temporarily (e.g., `0.4`)
- Check Double-Take logs for errors

### 12.8 OTA Updates Not Working

- Ensure ESP32 is on the same network as your development machine
- Check hostname: `ping esp32-smartlock.local`
- Verify firewall allows mDNS and port 3232

---

## 13. Security Best Practices

### 13.1 Credential Management

- Never commit `config.h` to Git (it's in `.gitignore`)
- Use `config_example.h` as template only
- Use strong, unique passwords for MQTT, Wi-Fi, and HA
- Rotate Telegram tokens and Sinric Pro credentials periodically

### 13.2 Network Security

- Disable anonymous access in Mosquitto for production
- Consider TLS/SSL for MQTT (port 8883)
- Block external access to MQTT port (1883/8883) at your router
- Block external access to DeepStack port
- Use VPN or Home Assistant Cloud for remote access

### 13.3 Physical Security

- Fail-safe relay: door defaults to locked on power loss
- Keep a physical key as backup
- Multiple RFID cards for family members

### 13.4 Face Recognition Security

- Set minimum 60% confidence — test thoroughly before relying on it
- Use zone-based detection to ignore hallway traffic
- Restrict face unlock to certain hours (e.g., 8am–11pm)
- Monitor for false positives

### 13.5 Monitoring & Alerts

- Enable all Telegram notifications (unauthorized, blocked, errors)
- All lock/unlock events published to MQTT for HA history
- Run weekly `/status` checks via Telegram
- Update face training photos quarterly

---

## 14. Future Enhancements

- **Multiple doors**: Clone ESP32 setup for additional doors
- **Web dashboard**: Custom UI showing lock status and history
- **Fingerprint sensor**: Add biometric access method
- **Keypad**: PIN code entry as backup
- **Battery backup**: UPS for ESP32 and lock during power outages
- **Cloud logging**: Send events to cloud database for long-term storage
- **Access scheduling**: Time-based access rules per user
- **Guest codes**: Temporary RFID codes that expire
- **Alarm integration**: Lock/unlock based on alarm state

---

## 15. Credits & License

This project integrates multiple open-source components:

- [ESP32](https://www.espressif.com/) by Espressif
- [Home Assistant](https://www.home-assistant.io/) by the Home Assistant Community
- [Frigate](https://frigate.video/) by Blake Blackshear
- [Double-Take](https://github.com/jakowenko/double-take) by Jakowenko
- [DeepStack](https://deepstack.cc/) by DeepQuest AI
- [Sinric Pro](https://sinric.pro/) by Sinric
- [Telegram Bot API](https://core.telegram.org/bots/api) by Telegram

**License:** MIT — feel free to fork, modify, and share improvements!

---

## 16. Getting Help

If you run into issues:

1. Check **Serial Monitor** output (115200 baud)
2. Review this troubleshooting section
3. Check component logs (Frigate, Double-Take, HA)
4. Test each component independently
5. Open an issue on GitHub with:
   - Detailed description
   - Serial Monitor output
   - Configuration (with secrets removed)
   - Steps to reproduce

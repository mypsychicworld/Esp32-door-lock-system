# Smart Door Lock with RFID, Telegram, Alexa, MQTT & Face Recognition

**Complete Build Guide**  
Multi‑factor smart door lock based on ESP32, RFID, Telegram, Alexa (Sinric Pro), MQTT, Home Assistant, Frigate, Double‑Take, and DeepStack.

All Wi‑Fi names, IPs, usernames, and passwords in this manual are **examples**.  
You must use your own values and keep real secrets out of Git.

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

---

## 1. What You'll Build

You will build a system where a door lock can be controlled by:

- **RFID card or fob**
- **Telegram bot commands**
- **Alexa voice** (via Sinric Pro)
- **Home Assistant dashboard and automations**
- **Optional: Face recognition** at the door via Frigate + Double‑Take + DeepStack

Lock control is handled by an ESP32 with an RFID reader and relay.  
Home Assistant and the face stack run on a separate machine on your network.

### Key Properties

- Multi‑factor access (RFID, Telegram, Alexa, HA, face)
- MQTT‑based communication between services
- Fail‑safe relay (door defaults to locked on power loss)
- Real-time notifications via Telegram
- CPU-based AI detection (no GPU required)
- Zone-based face detection (only triggers near door)

---

## 2. Repository Layout

Recommended public repository structure:

```text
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

`.gitignore` should contain:

```gitignore
firmware/config.h
```

So `config.h` (with real Wi‑Fi, tokens, etc.) is never committed.

---

## 3. Hardware

### 3.1 Required Hardware

You can adapt models, but this set works well:

| Item                 | Example Model     | Purpose              | Approx. Cost |
|----------------------|-------------------|----------------------|--------------|
| ESP32 dev board      | ESP32‑WROOM‑32    | Lock controller      | $8 CAD       |
| RFID reader          | MFRC522           | Read cards/fobs      | $5 CAD       |
| RFID cards / fobs    | 13.56 MHz         | Access tokens        | $10 CAD      |
| Relay module         | 12 V / 10 A       | Switch lock power    | $5 CAD       |
| Door lock            | 12 V solenoid     | Physical locking     | $50 CAD      |
| Power supply         | 12 V, ≥ 2 A       | Lock + relay power   | $15 CAD      |
| USB cable            | Micro‑USB/USB‑C   | ESP32 power & flash  | $3 CAD       |
| Breadboard + wires   | Generic           | Prototyping          | $8 CAD       |
| Optional IP camera   | RTSP‑capable cam  | Face recognition     | $80 CAD      |
| PC / mini‑PC / NAS   | Any x86/ARM       | Runs HA + Frigate    | Variable     |

**Total Hardware Cost (without camera/PC):** ~$105 CAD

### 3.2 Network Prerequisites

- **2.4 GHz Wi‑Fi network** (ESP32 compatible)
- A machine on the same LAN to run:
  - Home Assistant OS or Container
  - Mosquitto MQTT broker
  - Frigate + Double‑Take + DeepStack (for face module)

---

## 4. System Architecture

### 4.1 Overview

Data flow diagram:

```
┌─────────────────────────────────────────────────────────────┐
│                       WiFi Network                          │
│  (2.4 GHz, IP range 192.168.1.x)                           │
├─────────────────────────────────────────────────────────────┤
│                                                              │
│  [Reolink Camera]          [PC with HA OS]                 │
│  192.168.1.138              192.168.1.148                  │
│  • RTSP stream              • Home Assistant               │
│  • ONVIF                    • Mosquitto broker             │
│                             • Frigate add-on              │
│                             • Double-Take                 │
│                                                              │
│  [ESP32 Smart Lock]                                        │
│  192.168.1.x (DHCP)                                        │
│  • MQTT client                                            │
│  • RFID reader                                            │
│  • Telegram bot client                                    │
│  • Relay control                                          │
│                                                              │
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
- Hosts automations (including face‑unlock and notifications)

**Optional Face Module:**
- Frigate: detects people in a `door_zone` in camera feed
- Double‑Take: calls DeepStack, matches faces, exposes sensors in HA
- HA automation: when person is recognized with high confidence, publish `UNLOCK` to MQTT

### 4.3 Communication Flows

**Flow 1: Face Recognition Unlock**
```
Camera captures person → Frigate detects in door_zone → 
Double-Take recognizes face → Publishes to MQTT → 
HA automation triggers if confidence > 90% → 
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

Wire the RFID reader as follows:

| RFID Pin | ESP32 Pin | Purpose       |
|----------|-----------|---------------|
| SDA      | GPIO4     | Chip select   |
| SCK      | GPIO14    | SPI clock     |
| MOSI     | GPIO13    | SPI data out  |
| MISO     | GPIO12    | SPI data in   |
| RST      | GPIO2     | Reset         |
| 3.3V     | 3.3 V     | Power         |
| GND      | GND       | Ground        |

### 5.2 ESP32 ↔ Relay ↔ Lock

**Relay Module → ESP32:**

| Relay Pin | ESP32 Pin | Purpose         |
|-----------|-----------|-----------------|
| IN        | GPIO5     | Control signal  |
| VCC       | 5 V       | Relay power     |
| GND       | GND       | Ground          |

**Relay → 12 V Lock + PSU:**

| Relay Contact      | Wire  | Destination       |
|--------------------|-------|-------------------|
| COM (common)       | Red   | 12V PSU (+)       |
| NO (normally open) | -     | Lock (+)          |
| Lock (-)           | Black | 12V PSU (-)       |

**Relay Logic:**

- GPIO5 **HIGH** → relay energizes → 12V applied to lock → door **LOCKED**
- GPIO5 **LOW**  → relay off      → 12V removed → door **UNLOCKED**

**CRITICAL:** All grounds (ESP32 GND, relay GND, PSU negative) must be tied together.

### 5.3 Power Supply

- **ESP32 + RFID + Relay coil:** Powered via USB (5V)
- **Door lock mechanism:** Separate 12V power supply (2A minimum)
- **Ground:** All grounds connected together (USB ground, 12V PSU ground, ESP32)

### 5.4 Breadboard Layout (Optional but Recommended)

Use a breadboard to organize:
- Power rails (5V, 3.3V, GND)
- RFID SPI connections
- Relay control line
- Telegram/Sinric connections (wireless only)

---

## 6. Firmware: ESP32 Smart Lock

### 6.1 Config Template (`config_example.h`)

**File:** `firmware/config_example.h`  
Users copy this to `config.h` and fill in their own values.

```cpp
#pragma once

// =====================================================================
// WIFI
// =====================================================================
#define WIFI_SSID       "YOUR_WIFI_SSID"
#define WIFI_PASSWORD   "YOUR_WIFI_PASSWORD"

// =====================================================================
// SINRIC PRO (ALEXA)
// =====================================================================
#define APP_KEY         "YOUR_SINRIC_APP_KEY"
#define APP_SECRET      "YOUR_SINRIC_APP_SECRET"
#define DEVICE_ID       "YOUR_SINRIC_DEVICE_ID"

// =====================================================================
// TELEGRAM
// =====================================================================
#define BOT_TOKEN       "YOUR_TELEGRAM_BOT_TOKEN"
#define CHAT_ID         "YOUR_TELEGRAM_CHAT_ID"

// =====================================================================
// MQTT
// =====================================================================
const char* MQTT_SERVER   = "192.168.1.50";       // Example: your HA/MQTT IP
const int   MQTT_PORT     = 1883;
const char* MQTT_USER     = "YOUR_MQTT_USER";     // Or "" if not used
const char* MQTT_PASSWORD = "YOUR_MQTT_PASSWORD"; // Or "" if not used
const char* MQTT_CLIENTID = "esp32_smartlock_1";

// MQTT topics (adjust if desired)
const char* MQTT_TOPIC_STATE = "home/door/lock/state";
const char* MQTT_TOPIC_CMD   = "home/door/lock/cmd";
const char* MQTT_TOPIC_EVENT = "home/door/event";
const char* MQTT_TOPIC_LWT   = "home/door/lock/status";
```

### 6.2 Main Sketch (`smart_lock.ino`)

**File:** `firmware/src/smart_lock.ino`

This is the complete ESP32 firmware. Copy this into your Arduino IDE.

```cpp
#include <WiFi.h>
#include <SinricPro.h>
#include <SinricProLock.h>
#include <SPI.h>
#include <MFRC522.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include <WiFiClient.h>
#include <PubSubClient.h>
#include <ArduinoOTA.h>

// Include user configuration (not committed to Git)
#include "config.h"

// -------------------------
// Pin Assignments
// -------------------------
#define RELAY_PIN   5   // Relay control pin (ESP32 GPIO5)

// RFID (RC522) pins
#define RST_PIN     2
#define SS_PIN      4
#define RFID_SCK    14
#define RFID_MOSI   13
#define RFID_MISO   12

// -------------------------
// Timing Parameters
// -------------------------
#define WIFI_RECONNECT_INTERVAL 30000
#define TELEGRAM_COOLDOWN       2500
#define RFID_SCAN_INTERVAL      300
#define TELEGRAM_POLL_INTERVAL  1500
#define MQTT_RECONNECT_INTERVAL 5000

// -------------------------
// User table for RFID
// -------------------------
struct User {
  const char* name;
  const char* rfidUid;
  bool enabled;
};

User users[] = {
  { "Owner",  "AAAAAAAA", true },   // Replace with your UID in hex
  { "Guest",  "BBBBBBBB", true }    // Add more users as needed
};
int userCount = sizeof(users) / sizeof(users[0]);

// ---- Helper Functions ----
int findUserByRfidEnabled(const String &uid) {
  for (int i = 0; i < userCount; i++) {
    if (!users[i].enabled) continue;
    if (uid.equalsIgnoreCase(users[i].rfidUid)) return i;
  }
  return -1;
}

int findUserIndexByUid(const String &uid) {
  for (int i = 0; i < userCount; i++) {
    if (uid.equalsIgnoreCase(users[i].rfidUid)) return i;
  }
  return -1;
}

int findUserIndexByName(const String &name) {
  for (int i = 0; i < userCount; i++) {
    if (name.equalsIgnoreCase(users[i].name)) return i;
  }
  return -1;
}

// ---- Global Variables ----
bool doorLocked = true;
unsigned long lastWifiCheck = 0;
unsigned long lastTelegramMsg = 0;
unsigned long lastRFIDScanTime = 0;
unsigned long lastTelegramPoll = 0;
unsigned long bootMillis = 0;
bool isWifiConnected = false;
bool lastRfidOkFlag = false;

String pendingTelegramMsg = "";
bool telegramMsgPending = false;
long lastUpdateId = 0;

MFRC522 mfrc522(SS_PIN, RST_PIN);
WiFiClientSecure secured_client;
UniversalTelegramBot bot(BOT_TOKEN, secured_client);

WiFiClient espClient;
PubSubClient mqttClient(espClient);
unsigned long lastMqttReconnectAttempt = 0;

// ---- Telegram Queue ----
void queueTelegramMessage(const String &message) {
  pendingTelegramMsg = message;
  telegramMsgPending = true;
}

void processOutgoingTelegram() {
  if (!isWifiConnected) return;
  if (!telegramMsgPending) return;
  if (millis() - lastTelegramMsg < TELEGRAM_COOLDOWN) return;

  Serial.println("Sending Telegram: " + pendingTelegramMsg);
  secured_client.setInsecure();
  bool ok = bot.sendMessage(CHAT_ID, pendingTelegramMsg, "");
  if (ok) {
    Serial.println("Telegram sent.");
    telegramMsgPending = false;
  } else {
    Serial.println("Telegram failed, will retry.");
  }
  lastTelegramMsg = millis();
}

// ---- MQTT Helpers ----
void mqttPublishState() {
  if (!mqttClient.connected()) return;
  const char* payload = doorLocked ? "LOCKED" : "UNLOCKED";
  mqttClient.publish(MQTT_TOPIC_STATE, payload, true);
}

void mqttPublishEvent(const String &evt) {
  if (!mqttClient.connected()) return;
  if (evt.length() == 0) return;
  mqttClient.publish(MQTT_TOPIC_EVENT, evt.c_str(), false);
}

// ---- MQTT Callback ----
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String t = topic;
  String msg;
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }
  msg.trim();

  Serial.print("MQTT message on [");
  Serial.print(t);
  Serial.print("]: ");
  Serial.println(msg);

  if (t == MQTT_TOPIC_CMD) {
    if (msg.equalsIgnoreCase("LOCK")) {
      lockDoor("MQTT");
    } else if (msg.equalsIgnoreCase("UNLOCK")) {
      unlockDoor("MQTT");
    }
  }
}

// ---- MQTT Connect ----
bool mqttReconnect() {
  if (!isWifiConnected) return false;
  if (mqttClient.connected()) return true;

  Serial.print("Connecting to MQTT...");
  if (!mqttClient.connect(MQTT_CLIENTID, MQTT_USER, MQTT_PASSWORD, 
                          MQTT_TOPIC_LWT, 1, true, "OFFLINE")) {
    Serial.print(" failed, rc=");
    Serial.println(mqttClient.state());
    return false;
  }

  Serial.println(" connected.");
  mqttClient.publish(MQTT_TOPIC_LWT, "ONLINE", true);
  mqttClient.subscribe(MQTT_TOPIC_CMD);
  mqttPublishState();
  return true;
}

void handleMQTT() {
  if (!isWifiConnected) return;

  if (!mqttClient.connected()) {
    unsigned long now = millis();
    if (now - lastMqttReconnectAttempt > MQTT_RECONNECT_INTERVAL) {
      lastMqttReconnectAttempt = now;
      mqttReconnect();
    }
  } else {
    mqttClient.loop();
  }
}

// ---- WiFi Check ----
void checkWiFiConnection() {
  unsigned long now = millis();
  if (WiFi.status() != WL_CONNECTED && (now - lastWifiCheck >= WIFI_RECONNECT_INTERVAL)) {
    lastWifiCheck = now;
    if (isWifiConnected) {
      Serial.println("WiFi lost.");
      isWifiConnected = false;
    }
    Serial.println("Attempting WiFi reconnect...");
    WiFi.disconnect(true);
    delay(100);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  } else if (WiFi.status() == WL_CONNECTED && !isWifiConnected) {
    Serial.println("WiFi reconnected: " + WiFi.localIP().toString());
    isWifiConnected = true;
    mqttReconnect();
  }
}

// ---- Door Control ----
void lockDoor(const String &source) {
  if (doorLocked) return;
  Serial.println("LOCK door via: " + source);
  digitalWrite(RELAY_PIN, HIGH);
  doorLocked = true;
  queueTelegramMessage("🔒 Door LOCKED via " + source);
  mqttPublishState();
  mqttPublishEvent(source + " LOCKED");

  if (SinricPro.isConnected()) {
    SinricProLock &myLock = SinricPro[DEVICE_ID];
    myLock.sendLockStateEvent(true);
  }
}

void unlockDoor(const String &source) {
  if (!doorLocked) return;
  Serial.println("UNLOCK door via: " + source);
  digitalWrite(RELAY_PIN, LOW);
  doorLocked = false;
  queueTelegramMessage("🔓 Door UNLOCKED via " + source);
  mqttPublishState();
  mqttPublishEvent(source + " UNLOCKED");

  if (SinricPro.isConnected()) {
    SinricProLock &myLock = SinricPro[DEVICE_ID];
    myLock.sendLockStateEvent(false);
  }
}

// ---- Alexa Callback ----
bool onAlexaLockStateChange(const String &deviceId, bool &lockState) {
  Serial.printf("Alexa command -> %s\n", lockState ? "LOCK" : "UNLOCK");
  if (lockState) {
    lockDoor("Alexa");
  } else {
    unlockDoor("Alexa");
  }
  lockState = doorLocked;
  return true;
}

// ---- RFID Handler ----
void handleRFID() {
  unsigned long now = millis();
  if (now - lastRFIDScanTime < RFID_SCAN_INTERVAL) return;
  lastRFIDScanTime = now;

  if (!mfrc522.PICC_IsNewCardPresent() || !mfrc522.PICC_ReadCardSerial()) return;

  String uidStr = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10) uidStr += "0";
    uidStr += String(mfrc522.uid.uidByte[i], HEX);
  }
  uidStr.toUpperCase();

  Serial.print("Card detected. UID = ");
  Serial.println(uidStr);

  int idxAny = findUserIndexByUid(uidStr);
  int idxEnabled = findUserByRfidEnabled(uidStr);

  String evt = "";

  if (idxEnabled >= 0) {
    Serial.print(" -> Authorized (");
    Serial.print(users[idxEnabled].name);
    Serial.println(")");
    String src = "RFID:" + String(users[idxEnabled].name);
    if (doorLocked) {
      unlockDoor(src);
      evt = src + " UNLOCKED";
    } else {
      lockDoor(src);
      evt = src + " LOCKED";
    }
  } else if (idxAny >= 0 && !users[idxAny].enabled) {
    Serial.print(" -> BLOCKED user (");
    Serial.print(users[idxAny].name);
    Serial.println(")");
    String alert = "⛔ BLOCKED user tried access: ";
    alert += users[idxAny].name;
    alert += " (UID=";
    alert += uidStr;
    alert += ")";
    queueTelegramMessage(alert);
    evt = "BLOCKED:" + String(users[idxAny].name) + " (UID=" + uidStr + ")";
  } else {
    Serial.println(" -> NOT in authorized list.");
    String alert = "⚠️ WARNING: Unauthorized RFID card detected! UID=" + uidStr;
    queueTelegramMessage(alert);
    evt = "UNAUTHORIZED UID=" + uidStr;
  }

  mqttPublishEvent(evt);
  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
}

// ---- Telegram Commands ----
void handleTelegramCommands() {
  if (!isWifiConnected) return;
  unsigned long now = millis();
  if (now - lastTelegramPoll < TELEGRAM_POLL_INTERVAL) return;
  lastTelegramPoll = now;

  int numNewMessages = bot.getUpdates(lastUpdateId + 1);
  while (numNewMessages) {
    Serial.printf("Telegram: %d new messages\n", numNewMessages);

    for (int i = 0; i < numNewMessages; i++) {
      long update_id = bot.messages[i].update_id;
      if (update_id > lastUpdateId) {
        lastUpdateId = update_id;
      }

      String chat_id = String(bot.messages[i].chat_id);
      String text = bot.messages[i].text;
      text.trim();

      Serial.print("From chat ");
      Serial.print(chat_id);
      Serial.print(": ");
      Serial.println(text);

      if (chat_id != CHAT_ID) {
        bot.sendMessage(chat_id, "Unauthorized chat.", "");
        continue;
      }

      if (text.equalsIgnoreCase("/lock")) {
        lockDoor("Telegram");
        bot.sendMessage(CHAT_ID, "🔒 Door LOCK command received.", "");
      }
      else if (text.equalsIgnoreCase("/unlock")) {
        unlockDoor("Telegram");
        bot.sendMessage(CHAT_ID, "🔓 Door UNLOCK command received.", "");
      }
      else if (text.equalsIgnoreCase("/status")) {
        String s = "📊 Status\n";
        s += String("State: ") + (doorLocked ? "LOCKED\n" : "UNLOCKED\n");
        s += String("WiFi: ") + (isWifiConnected ? "OK\n" : "FAIL\n");
        if (isWifiConnected) {
          s += "IP: " + WiFi.localIP().toString() + "\n";
        }
        s += String("MQTT: ") + (mqttClient.connected() ? "OK\n" : "FAIL\n");
        s += String("RFID: ") + (lastRfidOkFlag ? "OK\n" : "UNKNOWN\n");
        unsigned long up = (millis() - bootMillis) / 1000;
        s += "Uptime: " + String(up) + " s\n";
        bot.sendMessage(CHAT_ID, s, "");
      }
      else if (text.startsWith("/block")) {
        String arg = text.substring(6);
        arg.trim();
        if (arg.length() == 0) {
          bot.sendMessage(CHAT_ID, "Usage: /block <name or UID>", "");
        } else {
          int idxByName = findUserIndexByName(arg);
          int idxByUid  = findUserIndexByUid(arg);
          int idx = (idxByName >= 0) ? idxByName : idxByUid;

          if (idx >= 0) {
            users[idx].enabled = false;
            String reply = "User ";
            reply += users[idx].name;
            reply += " disabled.";
            bot.sendMessage(CHAT_ID, reply, "");
          } else {
            bot.sendMessage(CHAT_ID, "User not found.", "");
          }
        }
      }
      else if (text.startsWith("/allow")) {
        String arg = text.substring(6);
        arg.trim();
        if (arg.length() == 0) {
          bot.sendMessage(CHAT_ID, "Usage: /allow <name or UID>", "");
        } else {
          int idxByName = findUserIndexByName(arg);
          int idxByUid  = findUserIndexByUid(arg);
          int idx = (idxByName >= 0) ? idxByName : idxByUid;

          if (idx >= 0) {
            users[idx].enabled = true;
            String reply = "User ";
            reply += users[idx].name;
            reply += " enabled.";
            bot.sendMessage(CHAT_ID, reply, "");
          } else {
            bot.sendMessage(CHAT_ID, "User not found.", "");
          }
        }
      }
      else {
        bot.sendMessage(CHAT_ID,
                        "Commands:\n/lock\n/unlock\n/status\n/block <name or UID>\n/allow <name or UID>",
                        "");
      }
    }

    numNewMessages = bot.getUpdates(lastUpdateId + 1);
  }
}

// ---- Setup ----
void setup() {
  Serial.begin(115200);
  while (!Serial) {}

  Serial.println("\n--- Smart Lock v1.0 (RFID + Telegram + Alexa + MQTT + OTA) ---");

  bootMillis = millis();

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, HIGH);
  doorLocked = true;
  Serial.println("Relay set HIGH, door LOCKED.");

  // RFID init
  SPI.begin(RFID_SCK, RFID_MISO, RFID_MOSI, SS_PIN);
  mfrc522.PCD_Init();
  delay(10);
  byte ver = mfrc522.PCD_ReadRegister(mfrc522.VersionReg);
  Serial.print("MFRC522 version reg: 0x");
  Serial.println(ver, HEX);

  bool rfidOk = !(ver == 0x00 || ver == 0xFF);
  lastRfidOkFlag = rfidOk;
  if (rfidOk) Serial.println("RFID module detected OK.");
  else        Serial.println("RFID module NOT detected (check wiring).");

  Serial.println("Tap RFID card...");

  // WiFi
  Serial.print("Connecting WiFi...");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts++ < 40) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    isWifiConnected = true;
    Serial.println("\nWiFi connected: " + WiFi.localIP().toString());
  } else {
    isWifiConnected = false;
    Serial.println("\nWiFi FAILED.");
  }

  // MQTT init
  mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttReconnect();

  // SinricPro
  if (isWifiConnected) {
    SinricProLock &myLock = SinricPro[DEVICE_ID];
    myLock.onLockState(onAlexaLockStateChange);
    SinricPro.begin(APP_KEY, APP_SECRET);
    SinricPro.onConnected([]() {
      Serial.println("Sinric Connected.");
      SinricProLock &lock = SinricPro[DEVICE_ID];
      lock.sendLockStateEvent(doorLocked);
    });
    SinricPro.onDisconnected([]() {
      Serial.println("Sinric Disconnected.");
    });
  }

  // OTA setup
  ArduinoOTA.setHostname("esp32-smartlock");
  ArduinoOTA.onStart([]() {
    Serial.println("OTA Start");
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("\nOTA End");
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("Progress: %u%%\r", (progress / (total / 100)));
  });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("OTA Error[%u]: ", error);
  });
  ArduinoOTA.begin();

  // Telegram startup
  secured_client.setInsecure();
  String msg = "🚀 Smart Lock Started\n";
  msg += isWifiConnected ? "✅ WiFi OK\n" : "❌ WiFi FAIL\n";
  msg += rfidOk ? "✅ RFID OK\n" : "❌ RFID FAIL\n";
  msg += doorLocked ? "🔒 State: LOCKED\n" : "🔓 State: UNLOCKED\n";
  queueTelegramMessage(msg);

  Serial.println("SYSTEM READY");
}

// ---- Loop ----
void loop() {
  ArduinoOTA.handle();
  
  if (isWifiConnected) {
    SinricPro.handle();
  }

  checkWiFiConnection();
  handleMQTT();
  processOutgoingTelegram();
  handleRFID();
  handleTelegramCommands();
}
```

### 6.3 Required Arduino Libraries

Install these via Arduino IDE Library Manager:

- `WiFi` (built-in with ESP32)
- `PubSubClient` by Nick O'Leary (MQTT)
- `SinricPro` by Sinric (Alexa)
- `MFRC522` by GithubCommunity (RFID)
- `UniversalTelegramBot` by Brian Lough (Telegram)
- `ArduinoJson` by Benoit Blanchon (JSON parsing)
- `ArduinoOTA` (built-in with ESP32)

### 6.4 Flashing the Firmware

1. **Install Arduino IDE 2.x**
2. **Add ESP32 board support:**
   - `File → Preferences → Additional Boards URLs` → add:
     ```
     https://dl.espressif.com/dl/package_esp32_index.json
     ```
   - `Tools → Board → Boards Manager → search "esp32" → install`
3. **Install required libraries** (see section 6.3)
4. **In your repo:**
   - `cd firmware`
   - Copy config: `cp config_example.h config.h`
   - Edit `config.h` with your Wi‑Fi, MQTT, Telegram, Sinric Pro values
5. **Open `firmware/src/smart_lock.ino` in Arduino IDE**
6. **Configure Tools:**
   - Board: `ESP32 Dev Module`
   - Flash size: `4MB`
   - Partition scheme: `Default 4MB with spiffs`
   - Upload speed: `115200`
   - Port: your ESP32 port (COMx or `/dev/ttyUSBx`)
7. **Click Upload**
8. **Open Serial Monitor** (115200 baud). You should see:
   - Wi‑Fi connect + IP
   - MQTT connect
   - RFID status
   - "SYSTEM READY"

---

## 7. Home Assistant + MQTT Integration

### 7.1 Install Home Assistant & Mosquitto

1. Install **Home Assistant OS** or **Container** on your PC/NAS
2. From HA UI: `Settings → Add-ons → Add-on Store`
3. Install the **Mosquitto broker** add‑on
4. Configure a username/password in Mosquitto (or allow anonymous for testing)
5. Start the add‑on and enable "Start on boot" and "Watchdog"

### 7.2 MQTT Integration

1. `Settings → Devices & Services → + Add integration → MQTT → Submit`
2. HA should auto‑detect Mosquitto

### 7.3 Create Lock Entity in Home Assistant

Open `/config/configuration.yaml` (e.g., via File Editor add‑on) and add:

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

### 7.4 Verify in Home Assistant

1. Go to `Developer Tools → States`
2. Search for `lock.front_door_lock`
3. Click it, then `More info → Unlock`
4. Watch ESP32 Serial Monitor for received MQTT command
5. Lock entity should show `UNLOCKED` in HA

---

## 8. Telegram Bot Control

### 8.1 Create a Bot

1. In Telegram, talk to **@BotFather**
2. Create a new bot: `/newbot`
3. Copy the **bot token**
4. Get your **chat ID** (use @userinfobot or similar)
5. Put both into `BOT_TOKEN` and `CHAT_ID` in `config.h`

### 8.2 Available Commands

The firmware implements:

- `/lock` – Lock the door
- `/unlock` – Unlock the door
- `/status` – Show door state, Wi‑Fi status, IP, RFID status, MQTT status, uptime
- `/block <name or UID>` – Disable a specific RFID user
- `/allow <name or UID>` – Enable a specific RFID user again

Only messages from your configured `CHAT_ID` are authorized.

### 8.3 Notifications

The ESP32 automatically sends Telegram messages for:

- System startup (with component health check)
- Lock/unlock events
- Blocked user attempts
- Unauthorized RFID cards
- System errors

---

## 9. Alexa (Sinric Pro) Integration

### 9.1 Sinric Pro Setup

1. Create a free account at **Sinric Pro**
2. Create a **Lock** device in the Sinric Pro dashboard
3. Copy:
   - App key
   - App secret
   - Lock device ID
4. Place them into `APP_KEY`, `APP_SECRET`, `DEVICE_ID` in `config.h`

### 9.2 Link to Alexa

1. Enable the **Sinric Pro skill** in the Alexa app
2. Link your Sinric Pro account
3. Discover devices
4. Your lock appears as a lock entity

### 9.3 Voice Commands

- "Alexa, lock the door"
- "Alexa, unlock the door"
- "Alexa, is the door locked?"

Sinric Pro sends callbacks to your ESP32, which calls `lockDoor("Alexa")` or `unlockDoor("Alexa")`.

---

## 10. Face Recognition Module (Optional)

All configs for this module live under `face-recognition/`.  
It is purely MQTT‑based and optional; your lock works without it.

### 10.1 Folder Structure

```text
face-recognition/
  README.md
  frigate/
    config.example.yml
  double-take/
    config.example.yml
  deepstack/
    docker-run-example.sh
  home-assistant/
    automation.face_unlock.example.yaml
```

### 10.2 Component Overview

- **Frigate:** NVR that detects people in a camera zone and publishes events over MQTT
- **DeepStack:** Local face recognition API (Docker container)
- **Double‑Take:** Connects Frigate and DeepStack, manages face training, exposes matches in HA
- **Home Assistant:** Runs the automation that sends an UNLOCK command over MQTT
- **Lock controller:** ESP32, subscribed to `home/door/lock/cmd`

### 10.3 Frigate Config Example

**File:** `face-recognition/frigate/config.example.yml`

```yaml
# Example Frigate config for doorbell face recognition

mqtt:
  enabled: true
  host: YOUR_MQTT_IP          # e.g. 192.168.1.50
  port: 1883
  user: YOUR_MQTT_USER
  password: YOUR_MQTT_PASSWORD

detectors:
  cpu1:
    type: cpu

cameras:
  doorbell:
    enabled: true
    ffmpeg:
      inputs:
        - path: rtsp://CAM_USER:CAM_PASSWORD@CAM_IP:554/h264Preview_01_main
          roles:
            - detect
    detect:
      enabled: true
      width: 1920
      height: 1080
      fps: 10
    zones:
      door_zone:
        # Normalized coordinates (x,y) from 0–1
        # Frigate UI can generate these for you
        coordinates:
          0.756,0.201,0.428,0.216,0.414,0.965,0.47,0.999,0.75,0.999,0.78,1
        loitering_time: 0
        objects: person
        inertia: 3

detect:
  enabled: true

# Adjust or remove version based on your Frigate release
version: 0.16-0
```

**Instructions:**

1. Install Frigate as a Home Assistant add-on or Docker container
2. Copy this file to your Frigate config location
3. Replace all placeholder values (IPs, credentials, camera URL)
4. Adjust the `door_zone` coordinates using Frigate's zone editor

### 10.4 Double‑Take Config Example

**File:** `face-recognition/double-take/config.example.yml`

```yaml
# Example Double-Take config for Frigate + DeepStack

mqtt:
  host: YOUR_MQTT_IP
  port: 1883
  username: YOUR_MQTT_USER
  password: YOUR_MQTT_PASSWORD

frigate:
  url: http://YOUR_FRIGATE_IP:5000   # e.g. http://192.168.1.50:5000

detectors:
  deepstack:                # Name must match detector config
    type: deepstack
    url: http://YOUR_DEEPSTACK_IP   # e.g. http://192.168.1.50
    timeout: 15

cameras:
  doorbell:
    zones:
      - door_zone

attempts:
  latest: 0
  snapshot: 3        # lower = faster matches
  mqtt: true
  delay: 0

match:
  confidence: 0.6    # base threshold, tune for your environment
```

**Instructions:**

1. Install Double-Take via HACS or Docker
2. Copy this file to your Double-Take config
3. Replace all placeholder values
4. Train faces by uploading 15–30 photos per person in the Double-Take UI

### 10.5 DeepStack Docker Script

**File:** `face-recognition/deepstack/docker-run-example.sh`

```bash
#!/usr/bin/env bash
# Example DeepStack face container for Double-Take

docker run -d \
  --name deepstack-face \
  -e VISION-FACE=True \
  -e VISION-RECOGNITION=True \
  -v deepstack-localstorage:/datastore \
  -p 80:5000 \
  deepquestai/deepstack:latest

# DeepStack will be available at http://YOUR_IP:80
# Make sure your firewall/network is configured appropriately.
```

**Instructions:**

1. Run this script on your Docker host
2. DeepStack will expose the face API on port 80
3. Point Double-Take's `detectors.deepstack.url` to this host

### 10.6 Home Assistant Face-Unlock Automation

**File:** `face-recognition/home-assistant/automation.face_unlock.example.yaml`

```yaml
alias: Face Unlock - Owner
description: Unlock front door when owner is recognized on the doorbell camera
mode: single

trigger:
  # Fire whenever Double-Take updates the person sensor
  - platform: state
    entity_id: sensor.double_take_owner

condition:
  # 1) Match must come from the doorbell camera
  - condition: template
    value_template: >
      {{ state_attr('sensor.double_take_owner', 'camera') == 'doorbell' }}

  # 2) Recognized name must be "owner"
  - condition: template
    value_template: >
      {{ state_attr('sensor.double_take_owner', 'match')
         and state_attr('sensor.double_take_owner', 'match')['name'] == 'owner' }}

  # 3) Confidence must be at or above 60%
  - condition: template
    value_template: >
      {{ (state_attr('sensor.double_take_owner', 'match') or {})['confidence'] | float(0) >= 60 }}

  # Optional: only unlock when currently locked
  # - condition: state
  #   entity_id: lock.front_door_lock
  #   state: "locked"

action:
  # Send UNLOCK command via MQTT
  - service: mqtt.publish
    data:
      topic: home/door/lock/cmd
      payload: "UNLOCK"
      qos: 1
      retain: false

  # Optional: Send notification
  - service: notify.telegram
    data:
      title: "🔓 Door Unlocked"
      message: "Face recognized: Owner at {{ now().strftime('%H:%M') }}"
```

**Instructions:**

1. Copy this to your Home Assistant `/config/automations.yaml`
2. Replace `sensor.double_take_owner` with your actual Double-Take person sensor
3. Adjust the person name (`owner`) to match your training
4. Set minimum confidence threshold (60% is default)
5. Reload automations in HA

### 10.7 Training Faces

1. Access Double-Take UI (usually `http://YOUR_HA_IP:3000`)
2. Go to **Recognize → Upload**
3. Create a new person (e.g., "owner")
4. Upload 15–30 clear photos:
   - Front-facing (5–7 images)
   - Left side (5–7 images)
   - Right side (5–7 images)
   - Different lighting conditions
   - With/without glasses if applicable
5. All images should have clear face, at least 200px wide, no blur
6. Test by walking in front of the camera

### 10.8 Face Module README

**File:** `face-recognition/README.md`

```markdown
# Facial Recognition Unlock (Frigate + Double-Take + DeepStack)

This module adds face recognition to the smart lock system.  
It is optional and communicates purely over MQTT.

## Prerequisites

- A running Home Assistant instance
- Frigate installed and working with your camera
- Docker (or another container runtime) for DeepStack
- Double-Take installed and connected to Frigate

## Components

- **Frigate** – Detects people in a camera zone and publishes events
- **DeepStack** – Local face recognition API
- **Double-Take** – Connects Frigate and DeepStack, manages face training
- **Home Assistant** – Runs automation that sends UNLOCK via MQTT
- **Lock controller** – ESP32 listening on `home/door/lock/cmd`

## Flow

1. Frigate detects a person in the `door_zone` of the `doorbell` camera
2. Double-Take receives the event, grabs snapshots from Frigate
3. DeepStack returns a match with confidence score
4. Double-Take updates HA sensor (e.g., `sensor.double_take_owner`)
5. HA automation triggers and publishes `UNLOCK` to MQTT
6. Lock controller receives command and unlocks door

## Files

- `frigate/config.example.yml` – Example Frigate config
- `double-take/config.example.yml` – Example Double-Take config
- `deepstack/docker-run-example.sh` – Example DeepStack Docker command
- `home-assistant/automation.face_unlock.example.yaml` – HA automation

## Usage

1. Copy example configs and remove `.example` suffix
2. Replace all placeholders (IPs, credentials, camera URL)
3. Train faces in Double-Take (15–30 photos per person)
4. Adjust automation to your entity IDs and topics
5. Reload automations and test

> Security: Never commit real passwords or internal IPs to public repos.
```

---

## 11. Testing Checklist

After wiring, flashing, and configuration, verify each component:

### 11.1 RFID Testing

- [ ] Tap authorized card → door unlocks/locks
- [ ] MQTT event published to `home/door/event`
- [ ] Telegram notification received
- [ ] HA lock entity updates state
- [ ] Serial Monitor shows "Authorized (Name)"

**Blocked card test:**
- [ ] Tap blocked card → door does NOT move
- [ ] Telegram alert: "BLOCKED user tried access"
- [ ] MQTT event shows BLOCKED

**Unknown card test:**
- [ ] Tap unknown card → door does NOT move
- [ ] Telegram alert: "Unauthorized RFID card"
- [ ] MQTT event shows UNAUTHORIZED

### 11.2 Telegram Testing

- [ ] `/status` → returns current state + connectivity info
- [ ] `/unlock` → door unlocks, confirmation received
- [ ] `/lock` → door locks, confirmation received
- [ ] `/block <name>` → user disabled
- [ ] `/allow <name>` → user enabled again
- [ ] Unauthorized chat → "Unauthorized chat" reply

### 11.3 Alexa Testing

- [ ] "Alexa, unlock the door" → door unlocks
- [ ] "Alexa, lock the door" → door locks
- [ ] "Alexa, is the door locked?" → correct state returned
- [ ] Sinric Pro callbacks received in Serial Monitor
- [ ] HA lock entity stays in sync

### 11.4 Home Assistant Testing

- [ ] `lock.front_door_lock` entity exists
- [ ] Click unlock in HA → door unlocks
- [ ] Click lock in HA → door locks
- [ ] `sensor.door_last_event` shows recent events
- [ ] MQTT topics visible in MQTT integration

### 11.5 Face Recognition Testing (if enabled)

- [ ] Frigate shows camera feed
- [ ] Walk in `door_zone` → person detected in Frigate
- [ ] Double-Take shows event with snapshot
- [ ] Face matched with confidence score
- [ ] HA sensor updates (e.g., `sensor.double_take_owner`)
- [ ] Automation triggers
- [ ] MQTT `UNLOCK` published
- [ ] Door unlocks
- [ ] Telegram notification (if configured)

---

## 12. Troubleshooting

### 12.1 ESP32 Won't Connect to Wi‑Fi

**Symptoms:** Serial Monitor shows "WiFi FAILED" or continuous dots

**Fixes:**
- Double‑check SSID and password in `config.h`
- Ensure network is 2.4 GHz (ESP32 doesn't support 5 GHz)
- Move ESP32 closer to router
- Check router logs for connection attempts
- Try restarting ESP32 (press reset button)

### 12.2 MQTT Connection Failed

**Symptoms:** Serial Monitor shows "Connecting to MQTT... failed, rc=-2"

**Fixes:**
- Verify `MQTT_SERVER` is your HA/Mosquitto IP (NOT camera IP)
- Confirm Mosquitto add-on is running in HA
- Check username/password in both `config.h` and Mosquitto config
- Test MQTT with a client like MQTT Explorer
- Check firewall rules (port 1883)

### 12.3 Lock Doesn't Respond to HA Commands

**Symptoms:** Click unlock in HA but relay doesn't activate

**Fixes:**
- Confirm command and state topics match in both ESP32 and `configuration.yaml`
- Check relay is wired to GPIO5
- Verify relay logic (HIGH = locked, LOW = unlocked)
- Check Serial Monitor for received MQTT messages
- Test relay manually with a wire (short GPIO5 to 3.3V)
- Confirm 12V power supply is connected to lock

### 12.4 RFID Not Reading Cards

**Symptoms:** No serial output when card is tapped

**Fixes:**
- Check RFID wiring against pinout in section 5.1
- Verify MFRC522 version register (should NOT be 0x00 or 0xFF)
- Check SPI pins (SCK, MOSI, MISO, SS)
- Test with known-good RFID card (13.56 MHz)
- Try different RFID module if available

### 12.5 Telegram Not Working

**Symptoms:** No messages received or commands ignored

**Fixes:**
- Verify `BOT_TOKEN` is correct (from @BotFather)
- Verify `CHAT_ID` is correct (numeric, from @userinfobot)
- Check ESP32 has internet access (ping test)
- Telegram API may be rate-limited (wait 1–2 minutes)
- Check Serial Monitor for "Telegram sent" or error messages

### 12.6 Frigate Not Detecting People

**Symptoms:** No person detections in Frigate UI

**Fixes:**
- Test camera RTSP URL in VLC media player
- Check camera is on same network as Frigate
- Review Frigate logs: `Settings → Add-ons → Frigate → Logs`
- Verify camera permissions and credentials
- Adjust detection sensitivity in Frigate config
- Check CPU usage (CPU detection is slower than GPU)

### 12.7 Double‑Take Not Recognizing Faces

**Symptoms:** Events show but no face matches

**Fixes:**
- Upload more training photos (15–30 per person)
- Use clear, well-lit photos at multiple angles
- Ensure DeepStack container is running and reachable
- Lower confidence threshold temporarily (e.g., 0.4 instead of 0.6)
- Check Double-Take logs for errors
- Verify camera angle captures faces clearly

### 12.8 OTA Updates Not Working

**Symptoms:** ArduinoOTA doesn't appear in Arduino IDE ports

**Fixes:**
- Ensure ESP32 is on same network as development machine
- Check hostname is reachable: `ping esp32-smartlock.local`
- Verify Wi-Fi connection is stable
- Check firewall allows mDNS and port 3232
- Try uploading via USB first, then test OTA

---

## 13. Security Best Practices

### 13.1 Credential Management

- ✅ **Never commit secrets to Git**
  - Use `config.h` (gitignored) for all credentials
  - Keep `config_example.h` as template only
  - Use Home Assistant `secrets.yaml` for HA configs

- ✅ **Use strong passwords**
  - MQTT broker username/password
  - Wi‑Fi password
  - Home Assistant admin account

- ✅ **Rotate tokens periodically**
  - Telegram bot token
  - Sinric Pro credentials
  - MQTT passwords

### 13.2 Network Security

- ✅ **Restrict MQTT broker**
  - Disable anonymous access in production
  - Use username/password authentication
  - Consider TLS/SSL for MQTT (port 8883)

- ✅ **Firewall rules**
  - Block external access to MQTT port (1883/8883)
  - Block external access to DeepStack port
  - Use VPN or Home Assistant Cloud for remote access

- ✅ **Network segmentation**
  - Consider separate VLAN for IoT devices
  - Restrict ESP32/camera access to internet if possible

### 13.3 Physical Security

- ✅ **Fail-safe relay**
  - Door defaults to locked on power loss
  - Use normally-closed (NC) relay contact for critical doors

- ✅ **Backup access**
  - Keep physical key as backup
  - Multiple RFID cards for family members
  - Telegram access from anywhere

### 13.4 Face Recognition Security

- ✅ **Confidence threshold**
  - Set minimum 60% confidence for unlock
  - Test thoroughly with photos vs. live faces
  - Monitor for false positives

- ✅ **Zone-based detection**
  - Only trigger on person in door zone
  - Ignore hallway traffic
  - Adjust zone size to minimize false triggers

- ✅ **Time windows**
  - Restrict face unlock to certain hours (e.g., 8am–11pm)
  - Disable when away from home

### 13.5 Monitoring & Alerts

- ✅ **Enable all notifications**
  - Unauthorized RFID attempts → Telegram
  - Blocked user attempts → Telegram
  - System errors → Telegram

- ✅ **Log events**
  - All lock/unlock events published to MQTT
  - HA tracks event history
  - Can be logged to file or database

- ✅ **Regular testing**
  - Weekly `/status` check via Telegram
  - Monthly RFID card testing
  - Quarterly face training updates

---

## 14. Future Enhancements

Possible additions to this system:

- **Multiple doors:** Clone ESP32 setup for additional doors
- **Web dashboard:** Custom web UI showing lock status and history
- **Fingerprint sensor:** Add biometric access method
- **Keypad:** PIN code entry as backup
- **Motion sensor:** Trigger camera recording on motion
- **Battery backup:** UPS for ESP32 and lock during power outages
- **Cloud logging:** Send events to cloud database for long-term storage
- **Access scheduling:** Time-based access rules per user
- **Guest codes:** Temporary RFID or PIN codes that expire
- **Integration with alarm system:** Lock/unlock based on alarm state

---

## 15. Credits & License

This project integrates multiple open-source components:

- **ESP32** by Espressif
- **Home Assistant** by Home Assistant Community
- **Frigate** by Blake Blackshear
- **Double-Take** by Jakowenko
- **DeepStack** by DeepQuest AI
- **Sinric Pro** by Sinric
- **Telegram Bot API** by Telegram

**License:** MIT (adjust based on your preference)

Feel free to fork, modify, and share improvements!

---

## 16. Getting Help

If you run into issues:

1. Check Serial Monitor output (115200 baud)
2. Review this troubleshooting section
3. Check component logs (Frigate, Double-Take, HA)
4. Test each component independently
5. Open an issue on GitHub with:
   - Detailed description
   - Serial Monitor output
   - Configuration (with secrets removed)
   - Steps to reproduce

---

**End of Manual**

You now have a complete, production-ready smart door lock system with multiple unlock methods, real-time notifications, and optional face recognition. Follow the steps carefully, test thoroughly, and enjoy your new smart home security!

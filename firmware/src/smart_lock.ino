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

#include "config.h"   // user-provided, not committed

// ========================================================================================
// PIN DEFINITIONS
// ========================================================================================

#define RELAY_PIN   5
#define RST_PIN     2
#define SS_PIN      4
#define RFID_SCK    14
#define RFID_MOSI   13
#define RFID_MISO   12

// ========================================================================================
// TIMING CONSTANTS
// ========================================================================================

#define WIFI_RECONNECT_INTERVAL  30000
#define TELEGRAM_COOLDOWN        2500
#define RFID_SCAN_INTERVAL       100
#define TELEGRAM_POLL_INTERVAL   1500
#define MQTT_RECONNECT_INTERVAL  5000
#define RELAY_VERIFY_DELAY       150
#define ERROR_ALERT_COOLDOWN     300000
#define MQTT_IGNORE_WINDOW       500

// ========================================================================================
// USER DATABASE (EXAMPLE – REPLACE WITH YOUR OWN UIDs)
// ========================================================================================

struct User {
  const char* name;
  const char* rfidUid;
  bool enabled;
};

User users[] = {
  { "Owner",  "AAAAAAAA", true },   // replace with your card UID
  { "Guest",  "BBBBBBBB", true },
  { "Key1",   "CCCCCCCC", true },
  { "Key2",   "DDDDDDDD", true }
};
int userCount = sizeof(users) / sizeof(users[0]);

// ========================================================================================
// GLOBALS
// ========================================================================================

bool doorLocked      = true;
bool isWifiConnected = false;
bool lastRfidOkFlag  = false;

unsigned long bootMillis               = 0;
unsigned long lastWifiCheck            = 0;
unsigned long lastTelegramMsg          = 0;
unsigned long lastRFIDScanTime         = 0;
unsigned long lastTelegramPoll         = 0;
unsigned long lastMqttReconnectAttempt = 0;
unsigned long lastErrorAlert           = 0;

int relayFailureCount = 0;
int mqttFailureCount  = 0;

String pendingTelegramMsg = "";
bool telegramMsgPending   = false;
long lastUpdateId         = 0;

bool mqttJustConnected        = false;
unsigned long mqttConnectedTime = 0;

MFRC522 mfrc522(SS_PIN, RST_PIN);
WiFiClientSecure secured_client;
UniversalTelegramBot bot(BOT_TOKEN, secured_client);
WiFiClient espClient;
PubSubClient mqttClient(espClient);

// ========================================================================================
// HELPERS
// ========================================================================================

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

void queueTelegramMessage(const String &message) {
  pendingTelegramMsg = message;
  telegramMsgPending = true;
}

void sendErrorAlert(const String &error) {
  unsigned long now = millis();
  if (now - lastErrorAlert < ERROR_ALERT_COOLDOWN) {
    Serial.println("Alert suppressed: " + error);
    return;
  }
  lastErrorAlert = now;
  queueTelegramMessage("ERROR: " + error);
  Serial.println("ERROR: " + error);
}

// ========================================================================================
// MQTT
// ========================================================================================

void mqttPublishState() {
  if (!mqttClient.connected()) return;
  const char* payload = doorLocked ? "LOCKED" : "UNLOCKED";
  mqttClient.publish(MQTT_TOPIC_STATE, payload, true);
  Serial.println("MQTT state: " + String(payload));
}

void mqttPublishEvent(const String &evt) {
  if (!mqttClient.connected()) return;
  if (evt.length() == 0) return;
  mqttClient.publish(MQTT_TOPIC_EVENT, evt.c_str(), false);
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String t = topic;
  String msg;
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();

  Serial.println("MQTT [" + t + "]: '" + msg + "'");

  if (t == MQTT_TOPIC_CMD) {
    if (msg.length() == 0) {
      Serial.println("Ignoring empty command");
      return;
    }

    if (mqttJustConnected) {
      if (millis() - mqttConnectedTime < MQTT_IGNORE_WINDOW) {
        Serial.println("Ignoring retained command right after reconnect: " + msg);
        return;
      } else {
        mqttJustConnected = false;
      }
    }

    if (msg.equalsIgnoreCase("LOCK")) {
      if (doorLocked) { Serial.println("Already locked"); return; }
      lockDoor("MQTT");
    }
    else if (msg.equalsIgnoreCase("UNLOCK")) {
      if (!doorLocked) { Serial.println("Already unlocked"); return; }
      unlockDoor("MQTT");
    }
    else {
      Serial.println("Unknown command: " + msg);
    }
  }
}

bool mqttReconnect() {
  if (!isWifiConnected) return false;
  if (mqttClient.connected()) return true;

  Serial.print("Connecting MQTT...");

  bool connected = mqttClient.connect(
    MQTT_CLIENTID, MQTT_USER, MQTT_PASSWORD,
    MQTT_TOPIC_LWT, 0, true, "OFFLINE"
  );

  if (!connected) {
    mqttFailureCount++;
    Serial.println(" failed rc=" + String(mqttClient.state()));
    if (mqttFailureCount >= 5) {
      sendErrorAlert("MQTT failing! Count: " + String(mqttFailureCount));
    }
    return false;
  }

  Serial.println(" connected!");
  mqttFailureCount = 0;

  mqttClient.publish(MQTT_TOPIC_CMD, "", true);
  delay(200);

  mqttJustConnected  = true;
  mqttConnectedTime  = millis();

  if (!mqttClient.subscribe(MQTT_TOPIC_CMD)) {
    sendErrorAlert("MQTT subscribe failed!");
  } else {
    Serial.println("Subscribed to commands");
  }

  mqttClient.publish(MQTT_TOPIC_LWT, "ONLINE", true);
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
    if (mqttJustConnected && (millis() - mqttConnectedTime > MQTT_IGNORE_WINDOW)) {
      mqttJustConnected = false;
      Serial.println("MQTT ready for commands");
    }
  }
}

// ========================================================================================
// LOGGING
// ========================================================================================

void logAccess(const String &user, const String &action, const String &method) {
  unsigned long ts   = (millis() - bootMillis) / 1000;
  unsigned long hrs  = ts / 3600;
  unsigned long mins = (ts % 3600) / 60;
  unsigned long secs = ts % 60;

  char timeStr[20];
  sprintf(timeStr, "%02lu:%02lu:%02lu", hrs, mins, secs);

  Serial.printf("[%s] %s - %s via %s\n", timeStr, user.c_str(), action.c_str(), method.c_str());
  mqttPublishEvent(String(timeStr) + " | " + user + " | " + action + " | " + method);
}

// ========================================================================================
// LOCK CONTROL
// ========================================================================================

void lockDoor(const String &source) {
  if (doorLocked) { Serial.println("Already locked"); return; }

  Serial.println("LOCKING via: " + source);
  digitalWrite(RELAY_PIN, HIGH);
  delay(RELAY_VERIFY_DELAY);

  if (digitalRead(RELAY_PIN) != HIGH) {
    relayFailureCount++;
    digitalWrite(RELAY_PIN, HIGH);
    delay(RELAY_VERIFY_DELAY * 2);
    if (digitalRead(RELAY_PIN) != HIGH) {
      sendErrorAlert("Relay LOCK failure! Count: " + String(relayFailureCount));
      return;
    }
    relayFailureCount = 0;
  } else {
    relayFailureCount = 0;
  }

  doorLocked = true;
  queueTelegramMessage("Door LOCKED via " + source);
  mqttPublishState();
  logAccess(source, "LOCKED", source);

  if (SinricPro.isConnected()) {
    SinricProLock &myLock = SinricPro[DEVICE_ID];
    myLock.sendLockStateEvent(true);
  }
}

void unlockDoor(const String &source) {
  if (!doorLocked) { Serial.println("Already unlocked"); return; }

  Serial.println("UNLOCKING via: " + source);
  digitalWrite(RELAY_PIN, LOW);
  delay(RELAY_VERIFY_DELAY);

  if (digitalRead(RELAY_PIN) != LOW) {
    relayFailureCount++;
    digitalWrite(RELAY_PIN, LOW);
    delay(RELAY_VERIFY_DELAY * 2);
    if (digitalRead(RELAY_PIN) != LOW) {
      sendErrorAlert("Relay UNLOCK failure! Count: " + String(relayFailureCount));
      return;
    }
    relayFailureCount = 0;
  } else {
    relayFailureCount = 0;
  }

  doorLocked = false;
  queueTelegramMessage("Door UNLOCKED via " + source);
  mqttPublishState();
  logAccess(source, "UNLOCKED", source);

  if (SinricPro.isConnected()) {
    SinricProLock &myLock = SinricPro[DEVICE_ID];
    myLock.sendLockStateEvent(false);
  }
}

// ========================================================================================
// TELEGRAM
// ========================================================================================

void processOutgoingTelegram() {
  if (!isWifiConnected) return;
  if (!telegramMsgPending) return;
  if (millis() - lastTelegramMsg < TELEGRAM_COOLDOWN) return;

  Serial.println("Sending Telegram...");
  secured_client.setInsecure();

  bool ok = bot.sendMessage(CHAT_ID, pendingTelegramMsg, "");

  if (ok) {
    Serial.println("Telegram sent");
    telegramMsgPending = false;
  } else {
    Serial.println("Telegram failed, retrying");
  }
  lastTelegramMsg = millis();
}

void handleTelegramCommands() {
  if (!isWifiConnected) return;
  if (millis() - lastTelegramPoll < TELEGRAM_POLL_INTERVAL) return;
  lastTelegramPoll = millis();

  int numNewMessages = bot.getUpdates(lastUpdateId + 1);

  while (numNewMessages) {
    Serial.println("Telegram: " + String(numNewMessages) + " messages");

    for (int i = 0; i < numNewMessages; i++) {
      long update_id = bot.messages[i].update_id;
      if (update_id > lastUpdateId) lastUpdateId = update_id;

      String chat_id = String(bot.messages[i].chat_id);
      String text    = bot.messages[i].text;
      text.trim();

      Serial.println("From " + chat_id + ": " + text);

      if (chat_id != CHAT_ID) {
        bot.sendMessage(chat_id, "Unauthorized.", "");
        continue;
      }

      if (text.equalsIgnoreCase("/lock")) {
        lockDoor("Telegram");
        bot.sendMessage(CHAT_ID, "Lock command executed", "");
      }
      else if (text.equalsIgnoreCase("/unlock")) {
        unlockDoor("Telegram");
        bot.sendMessage(CHAT_ID, "Unlock command executed", "");
      }
      else if (text.equalsIgnoreCase("/status")) {
        String s = "Smart Lock Status\n";
        s += "-----------------\n";
        s += String("State: ")  + (doorLocked ? "LOCKED\n" : "UNLOCKED\n");
        s += String("WiFi: ")   + (isWifiConnected ? "Connected\n" : "Disconnected\n");
        if (isWifiConnected) {
          s += "IP: " + WiFi.localIP().toString() + "\n";
          s += String("Signal: ") + WiFi.RSSI() + " dBm\n";
        }
        s += String("MQTT: ")   + (mqttClient.connected() ? "Connected\n" : "Disconnected\n");
        s += String("RFID: ")   + (lastRfidOkFlag ? "OK\n" : "Error\n");
        s += String("Relay Errors: ") + relayFailureCount + "\n";
        s += String("MQTT Errors: ")  + mqttFailureCount  + "\n";
        unsigned long up = (millis() - bootMillis) / 1000;
        s += "Uptime: " + String(up/3600) + "h " + String((up%3600)/60) + "m " + String(up%60) + "s";
        bot.sendMessage(CHAT_ID, s, "");
      }
      else if (text.startsWith("/block")) {
        String arg = text.substring(6);
        arg.trim();
        if (arg.length() == 0) {
          bot.sendMessage(CHAT_ID, "Usage: /block <name or UID>", "");
        } else {
          int idx = findUserIndexByName(arg);
          if (idx < 0) idx = findUserIndexByUid(arg);
          if (idx >= 0) {
            users[idx].enabled = false;
            String reply = "User blocked\nName: " + String(users[idx].name) +
                           "\nUID: " + String(users[idx].rfidUid);
            bot.sendMessage(CHAT_ID, reply, "");
            logAccess("Admin", "BLOCKED: " + String(users[idx].name), "Telegram");
          } else {
            bot.sendMessage(CHAT_ID, "User not found", "");
          }
        }
      }
      else if (text.startsWith("/allow")) {
        String arg = text.substring(6);
        arg.trim();
        if (arg.length() == 0) {
          bot.sendMessage(CHAT_ID, "Usage: /allow <name or UID>", "");
        } else {
          int idx = findUserIndexByName(arg);
          if (idx < 0) idx = findUserIndexByUid(arg);
          if (idx >= 0) {
            users[idx].enabled = true;
            String reply = "User enabled\nName: " + String(users[idx].name) +
                           "\nUID: " + String(users[idx].rfidUid);
            bot.sendMessage(CHAT_ID, reply, "");
            logAccess("Admin", "ENABLED: " + String(users[idx].name), "Telegram");
          } else {
            bot.sendMessage(CHAT_ID, "User not found", "");
          }
        }
      }
      else {
        String help = "Smart Lock Commands\n";
        help       += "-------------------\n";
        help       += "/lock   - Lock the door\n";
        help       += "/unlock - Unlock the door\n";
        help       += "/status - System status\n";
        help       += "/block <name or UID>\n";
        help       += "/allow <name or UID>";
        bot.sendMessage(CHAT_ID, help, "");
      }
    }

    numNewMessages = bot.getUpdates(lastUpdateId + 1);
  }
}

// ========================================================================================
// RFID
// ========================================================================================

void handleRFID() {
  if (millis() - lastRFIDScanTime < RFID_SCAN_INTERVAL) return;
  lastRFIDScanTime = millis();

  if (!mfrc522.PICC_IsNewCardPresent() || !mfrc522.PICC_ReadCardSerial()) return;

  String uidStr = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10) uidStr += "0";
    uidStr += String(mfrc522.uid.uidByte[i], HEX);
  }
  uidStr.toUpperCase();
  Serial.println("Card: " + uidStr);

  int idxAny     = findUserIndexByUid(uidStr);
  int idxEnabled = findUserByRfidEnabled(uidStr);

  if (idxEnabled >= 0) {
    Serial.println("Authorized: " + String(users[idxEnabled].name));
    String src = "RFID:" + String(users[idxEnabled].name);
    if (doorLocked) unlockDoor(src);
    else            lockDoor(src);
  }
  else if (idxAny >= 0 && !users[idxAny].enabled) {
    Serial.println("BLOCKED: " + String(users[idxAny].name));
    queueTelegramMessage("BLOCKED user tried access\nName: " + String(users[idxAny].name) +
                         "\nUID: " + uidStr);
    mqttPublishEvent("BLOCKED:" + String(users[idxAny].name));
    logAccess(users[idxAny].name, "BLOCKED", "RFID");
  }
  else {
    Serial.println("UNAUTHORIZED: " + uidStr);
    queueTelegramMessage("UNAUTHORIZED CARD\nUID: " + uidStr);
    mqttPublishEvent("UNAUTHORIZED UID=" + uidStr);
    logAccess("UNKNOWN UID=" + uidStr, "UNAUTHORIZED", "RFID");
  }

  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
}

// ========================================================================================
// WIFI & ALEXA
// ========================================================================================

void checkWiFiConnection() {
  unsigned long now = millis();
  if (WiFi.status() != WL_CONNECTED && (now - lastWifiCheck >= WIFI_RECONNECT_INTERVAL)) {
    lastWifiCheck = now;
    if (isWifiConnected) {
      Serial.println("WiFi lost!");
      isWifiConnected = false;
    }
    Serial.println("Reconnecting WiFi...");
    WiFi.disconnect(true);
    delay(100);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
  else if (WiFi.status() == WL_CONNECTED && !isWifiConnected) {
    Serial.println("WiFi back: " + WiFi.localIP().toString());
    isWifiConnected = true;
    mqttReconnect();
  }
}

bool onAlexaLockStateChange(const String &deviceId, bool &lockState) {
  Serial.println("Alexa: " + String(lockState ? "LOCK" : "UNLOCK"));
  if (lockState) lockDoor("Alexa");
  else           unlockDoor("Alexa");
  lockState = doorLocked;
  return true;
}

// ========================================================================================
// SETUP
// ========================================================================================

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("SMART LOCK - RFID + Telegram + Alexa + MQTT (Public Repo Build)");

  bootMillis = millis();

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, HIGH);
  doorLocked = true;
  Serial.println("Relay initialized (LOCKED)");

  // RFID
  SPI.begin(RFID_SCK, RFID_MISO, RFID_MOSI, SS_PIN);
  mfrc522.PCD_Init();
  delay(10);
  byte ver    = mfrc522.PCD_ReadRegister(mfrc522.VersionReg);
  bool rfidOk = !(ver == 0x00 || ver == 0xFF);
  lastRfidOkFlag = rfidOk;
  if (rfidOk) Serial.printf("RFID detected (version 0x%02X)\n", ver);
  else        Serial.println("RFID NOT detected!");

  // WiFi
  Serial.print("Connecting WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts++ < 40) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    isWifiConnected = true;
    Serial.println();
    Serial.println("WiFi: " + WiFi.localIP().toString());
  } else {
    isWifiConnected = false;
    Serial.println();
    Serial.println("WiFi FAILED");
  }

  // MQTT
  mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setKeepAlive(60);
  mqttClient.setSocketTimeout(10);
  mqttReconnect();

  // Sinric Pro (Alexa)
  if (isWifiConnected) {
    SinricProLock &myLock = SinricPro[DEVICE_ID];
    myLock.onLockState(onAlexaLockStateChange);
    SinricPro.begin(APP_KEY, APP_SECRET);
    SinricPro.onConnected([]() {
      Serial.println("Alexa connected");
      SinricProLock &lock = SinricPro[DEVICE_ID];
      lock.sendLockStateEvent(doorLocked);
    });
    SinricPro.onDisconnected([]() {
      Serial.println("Alexa disconnected");
    });
  }

  // OTA
  if (isWifiConnected) {
    ArduinoOTA.setHostname("esp32-smartlock");
    ArduinoOTA.setPassword("SET_YOUR_OTA_PASSWORD");
    ArduinoOTA.begin();
    Serial.println("OTA enabled");
  }

  // Startup Telegram
  secured_client.setInsecure();
  String msg = "Smart Lock Started\n";
  msg += isWifiConnected ? "WiFi: Connected\n" : "WiFi: FAIL\n";
  if (isWifiConnected) msg += "IP: " + WiFi.localIP().toString() + "\n";
  msg += rfidOk ? "RFID: OK\n" : "RFID: ERROR\n";
  msg += mqttClient.connected() ? "MQTT: Connected\n" : "MQTT: Pending\n";
  msg += doorLocked ? "State: LOCKED" : "State: UNLOCKED";
  queueTelegramMessage(msg);

  Serial.println("SYSTEM READY\n");
}

// ========================================================================================
// LOOP
// ========================================================================================

void loop() {
  if (isWifiConnected) {
    ArduinoOTA.handle();
    SinricPro.handle();
  }

  checkWiFiConnection();
  handleMQTT();
  processOutgoingTelegram();
  handleRFID();
  handleTelegramCommands();
}

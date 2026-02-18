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

// ========================================================================================
// PIN DEFINITIONS
// ========================================================================================

#define RELAY_PIN   5   // Relay control pin (ESP32 GPIO5)

// RFID (RC522) pins
#define RST_PIN     2
#define SS_PIN      4
#define RFID_SCK    14
#define RFID_MOSI   13
#define RFID_MISO   12

// ========================================================================================
// TIMING PARAMETERS
// ========================================================================================

#define WIFI_RECONNECT_INTERVAL  30000
#define TELEGRAM_COOLDOWN        2500
#define RFID_SCAN_INTERVAL       300
#define TELEGRAM_POLL_INTERVAL   1500
#define MQTT_RECONNECT_INTERVAL  5000

// ========================================================================================
// USER DATABASE (EXAMPLE - REPLACE WITH YOUR OWN UIDs)
// ========================================================================================

struct User {
  const char* name;
  const char* rfidUid;
  bool enabled;
};

User users[] = {
  { "Owner",  "AAAAAAAA", true },   // Replace with your card UID (hex, uppercase)
  { "Guest",  "BBBBBBBB", true }    // Add more users as needed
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

String pendingTelegramMsg = "";
bool telegramMsgPending   = false;
long lastUpdateId         = 0;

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

// ========================================================================================
// TELEGRAM QUEUE
// ========================================================================================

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

  Serial.println("MQTT [" + t + "]: " + msg);

  if (t == MQTT_TOPIC_CMD) {
    if (msg.equalsIgnoreCase("LOCK")) {
      lockDoor("MQTT");
    } else if (msg.equalsIgnoreCase("UNLOCK")) {
      unlockDoor("MQTT");
    }
  }
}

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

// ========================================================================================
// WIFI
// ========================================================================================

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

// ========================================================================================
// LOCK CONTROL
// ========================================================================================

void lockDoor(const String &source) {
  if (doorLocked) return;
  Serial.println("LOCK via: " + source);
  digitalWrite(RELAY_PIN, HIGH);
  doorLocked = true;
  queueTelegramMessage("Door LOCKED via " + source);
  mqttPublishState();
  mqttPublishEvent(source + " LOCKED");

  if (SinricPro.isConnected()) {
    SinricProLock &myLock = SinricPro[DEVICE_ID];
    myLock.sendLockStateEvent(true);
  }
}

void unlockDoor(const String &source) {
  if (!doorLocked) return;
  Serial.println("UNLOCK via: " + source);
  digitalWrite(RELAY_PIN, LOW);
  doorLocked = false;
  queueTelegramMessage("Door UNLOCKED via " + source);
  mqttPublishState();
  mqttPublishEvent(source + " UNLOCKED");

  if (SinricPro.isConnected()) {
    SinricProLock &myLock = SinricPro[DEVICE_ID];
    myLock.sendLockStateEvent(false);
  }
}

// ========================================================================================
// ALEXA CALLBACK
// ========================================================================================

bool onAlexaLockStateChange(const String &deviceId, bool &lockState) {
  Serial.printf("Alexa -> %s\n", lockState ? "LOCK" : "UNLOCK");
  if (lockState) lockDoor("Alexa");
  else           unlockDoor("Alexa");
  lockState = doorLocked;
  return true;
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
  Serial.println("Card UID: " + uidStr);

  int idxAny     = findUserIndexByUid(uidStr);
  int idxEnabled = findUserByRfidEnabled(uidStr);
  String evt     = "";

  if (idxEnabled >= 0) {
    Serial.println("Authorized: " + String(users[idxEnabled].name));
    String src = "RFID:" + String(users[idxEnabled].name);
    if (doorLocked) { unlockDoor(src); evt = src + " UNLOCKED"; }
    else            { lockDoor(src);   evt = src + " LOCKED";   }
  }
  else if (idxAny >= 0 && !users[idxAny].enabled) {
    Serial.println("BLOCKED: " + String(users[idxAny].name));
    queueTelegramMessage("BLOCKED user tried access: " + String(users[idxAny].name) +
                         " (UID=" + uidStr + ")");
    evt = "BLOCKED:" + String(users[idxAny].name) + " UID=" + uidStr;
  }
  else {
    Serial.println("UNAUTHORIZED: " + uidStr);
    queueTelegramMessage("WARNING: Unauthorized RFID card! UID=" + uidStr);
    evt = "UNAUTHORIZED UID=" + uidStr;
  }

  mqttPublishEvent(evt);
  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
}

// ========================================================================================
// TELEGRAM COMMANDS
// ========================================================================================

void handleTelegramCommands() {
  if (!isWifiConnected) return;
  if (millis() - lastTelegramPoll < TELEGRAM_POLL_INTERVAL) return;
  lastTelegramPoll = millis();

  int numNewMessages = bot.getUpdates(lastUpdateId + 1);

  while (numNewMessages) {
    Serial.printf("Telegram: %d new messages\n", numNewMessages);

    for (int i = 0; i < numNewMessages; i++) {
      long update_id = bot.messages[i].update_id;
      if (update_id > lastUpdateId) lastUpdateId = update_id;

      String chat_id = String(bot.messages[i].chat_id);
      String text    = bot.messages[i].text;
      text.trim();

      Serial.println("From " + chat_id + ": " + text);

      if (chat_id != CHAT_ID) {
        bot.sendMessage(chat_id, "Unauthorized chat.", "");
        continue;
      }

      if (text.equalsIgnoreCase("/lock")) {
        lockDoor("Telegram");
        bot.sendMessage(CHAT_ID, "Door LOCK command received.", "");
      }
      else if (text.equalsIgnoreCase("/unlock")) {
        unlockDoor("Telegram");
        bot.sendMessage(CHAT_ID, "Door UNLOCK command received.", "");
      }
      else if (text.equalsIgnoreCase("/status")) {
        String s = "Status\n------\n";
        s += String("State: ") + (doorLocked ? "LOCKED\n" : "UNLOCKED\n");
        s += String("WiFi: ")  + (isWifiConnected ? "OK\n" : "FAIL\n");
        if (isWifiConnected) s += "IP: " + WiFi.localIP().toString() + "\n";
        s += String("MQTT: ")  + (mqttClient.connected() ? "OK\n" : "FAIL\n");
        s += String("RFID: ")  + (lastRfidOkFlag ? "OK\n" : "UNKNOWN\n");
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
            bot.sendMessage(CHAT_ID, "User " + String(users[idx].name) + " disabled.", "");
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
          int idx = findUserIndexByName(arg);
          if (idx < 0) idx = findUserIndexByUid(arg);
          if (idx >= 0) {
            users[idx].enabled = true;
            bot.sendMessage(CHAT_ID, "User " + String(users[idx].name) + " enabled.", "");
          } else {
            bot.sendMessage(CHAT_ID, "User not found.", "");
          }
        }
      }
      else {
        bot.sendMessage(CHAT_ID,
          "Commands:\n/lock\n/unlock\n/status\n/block <name or UID>\n/allow <name or UID>", "");
      }
    }

    numNewMessages = bot.getUpdates(lastUpdateId + 1);
  }
}

// ========================================================================================
// SETUP
// ========================================================================================

void setup() {
  Serial.begin(115200);
  while (!Serial) {}

  Serial.println("\n--- Smart Lock v1.0 (RFID + Telegram + Alexa + MQTT + OTA) ---");

  bootMillis = millis();

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, HIGH);
  doorLocked = true;
  Serial.println("Relay HIGH -> door LOCKED.");

  // RFID init
  SPI.begin(RFID_SCK, RFID_MISO, RFID_MOSI, SS_PIN);
  mfrc522.PCD_Init();
  delay(10);
  byte ver    = mfrc522.PCD_ReadRegister(mfrc522.VersionReg);
  bool rfidOk = !(ver == 0x00 || ver == 0xFF);
  lastRfidOkFlag = rfidOk;
  if (rfidOk) Serial.printf("RFID detected (version 0x%02X)\n", ver);
  else        Serial.println("RFID NOT detected - check wiring.");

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
    Serial.println("\nWiFi connected: " + WiFi.localIP().toString());
  } else {
    isWifiConnected = false;
    Serial.println("\nWiFi FAILED.");
  }

  // MQTT
  mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttReconnect();

  // Sinric Pro (Alexa)
  if (isWifiConnected) {
    SinricProLock &myLock = SinricPro[DEVICE_ID];
    myLock.onLockState(onAlexaLockStateChange);
    SinricPro.begin(APP_KEY, APP_SECRET);
    SinricPro.onConnected([]() {
      Serial.println("Sinric Pro connected.");
      SinricProLock &lock = SinricPro[DEVICE_ID];
      lock.sendLockStateEvent(doorLocked);
    });
    SinricPro.onDisconnected([]() {
      Serial.println("Sinric Pro disconnected.");
    });
  }

  // OTA
  ArduinoOTA.setHostname("esp32-smartlock");
  ArduinoOTA.onStart([]() { Serial.println("OTA Start"); });
  ArduinoOTA.onEnd([]()   { Serial.println("\nOTA End"); });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("OTA: %u%%\r", (progress / (total / 100)));
  });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("OTA Error[%u]\n", error);
  });
  ArduinoOTA.begin();

  // Startup Telegram notification
  secured_client.setInsecure();
  String msg = "Smart Lock Started\n";
  msg += isWifiConnected ? "WiFi: OK\n" : "WiFi: FAIL\n";
  if (isWifiConnected) msg += "IP: " + WiFi.localIP().toString() + "\n";
  msg += rfidOk ? "RFID: OK\n" : "RFID: ERROR\n";
  msg += mqttClient.connected() ? "MQTT: OK\n" : "MQTT: Pending\n";
  msg += doorLocked ? "State: LOCKED" : "State: UNLOCKED";
  queueTelegramMessage(msg);

  Serial.println("SYSTEM READY\n");
}

// ========================================================================================
// LOOP
// ========================================================================================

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

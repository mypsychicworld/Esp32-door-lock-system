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
const char* MQTT_SERVER   = "192.168.1.50";       // Example: Home Assistant IP
const int   MQTT_PORT     = 1883;
const char* MQTT_USER     = "YOUR_MQTT_USERNAME"; // Or "" if not used
const char* MQTT_PASSWORD = "YOUR_MQTT_PASSWORD"; // Or "" if not used
const char* MQTT_CLIENTID = "esp32_smartlock_1";

// MQTT topics (you can keep defaults or change)
const char* MQTT_TOPIC_STATE = "home/door/lock/state";
const char* MQTT_TOPIC_CMD   = "home/door/lock/cmd";
const char* MQTT_TOPIC_EVENT = "home/door/event";
const char* MQTT_TOPIC_LWT   = "home/door/lock/status";

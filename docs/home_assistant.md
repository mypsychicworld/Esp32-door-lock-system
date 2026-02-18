# Home Assistant + MQTT Setup

## 1. Install Home Assistant

The easiest method is **Home Assistant OS** on a dedicated machine (Raspberry Pi, mini PC, or a VM).

- Download the image from the [Home Assistant installation page](https://www.home-assistant.io/installation/).
- Flash to an SD card or USB drive, or create a VM.
- Boot and complete the onboarding wizard at `http://homeassistant.local:8123`.

---

## 2. Install Mosquitto MQTT Broker

1. Go to **Settings → Add-ons → Add-on Store**.
2. Search for **Mosquitto broker** and install it.
3. Start the add-on and enable **Start on boot** and **Watchdog**.
4. In the Mosquitto add-on configuration, create a user:
   ```yaml
   logins:
     - username: mqtt_user
       password: your_mqtt_password
   ```
5. Restart the add-on.

Note the IP address of your Home Assistant server – this goes into `MQTT_SERVER` in `config.h`.

---

## 3. Add the MQTT Integration

1. Go to **Settings → Devices & Services → Add Integration**.
2. Search for **MQTT** and select it.
3. Broker: `localhost` (or `127.0.0.1` if asked for the host from HA's perspective).
4. Port: `1883`.
5. Enter the username and password you created above.
6. Click **Submit**.

---

## 4. Configure the Lock Entity

Add the following to your `configuration.yaml` (found in `/config/` on Home Assistant OS, or via the **File editor** add-on):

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
      availability_topic: "home/door/lock/status"
      payload_available: "ONLINE"
      payload_not_available: "OFFLINE"
      optimistic: false
      retain: true

  sensor:
    - name: "Door Last Event"
      unique_id: "door_last_event"
      state_topic: "home/door/event"
```

After editing, go to **Developer Tools → YAML → Check configuration**, then **Restart Home Assistant**.

---

## 5. Verify It Works

1. Open the **Overview** dashboard and find `lock.front_door_lock`.
2. Click the lock icon to send an `UNLOCK` command.
3. Watch the ESP32 Serial Monitor – you should see `MQTT [home/door/lock/cmd]: 'UNLOCK'` followed by the relay action.
4. The lock entity should update to `Unlocked` when the ESP32 publishes back to the state topic.

---

## 6. Add to Lovelace Dashboard

Example Lovelace card:

```yaml
type: entities
title: Front Door
entities:
  - entity: lock.front_door_lock
  - entity: sensor.door_last_event
    name: Last event
```

---

## 7. Telegram Bot Setup (Detail)

### Create a bot

1. Open Telegram and search for `@BotFather`.
2. Send `/newbot` and follow the prompts (choose a name and username).
3. BotFather will give you a token like `123456789:ABCdef...` – this is your `BOT_TOKEN`.

### Get your chat ID

1. Send any message to your new bot.
2. Visit `https://api.telegram.org/bot<YOUR_TOKEN>/getUpdates` in a browser.
3. Find `"chat":{"id":123456789}` – that number is your `CHAT_ID`.

### Put values in config.h

```cpp
#define BOT_TOKEN  "123456789:ABCdef..."
#define CHAT_ID    "123456789"
```

Note: `CHAT_ID` must be a string (quoted), not an integer.

---

## 8. MQTT Explorer (useful for debugging)

Download [MQTT Explorer](https://mqtt-explorer.com/) and connect it to your broker. You can:

- Watch all topics in real time.
- Manually publish `LOCK` or `UNLOCK` to `home/door/lock/cmd` to test without Home Assistant.
- Verify the ESP32 is publishing to `home/door/lock/state` and `home/door/event`.

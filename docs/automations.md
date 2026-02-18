# Home Assistant Automations

## Face Recognition Unlock

This automation fires when Double-Take recognizes a known person in front of the door with sufficient confidence, within allowed hours, and publishes an MQTT unlock command.

```yaml
- alias: Unlock Door on Face Recognition
  description: Unlock when owner is recognized with high confidence
  trigger:
    - platform: mqtt
      topic: "frigate/events"
  condition:
    - condition: template
      value_template: >
        {{ trigger.payload_json.after.label == 'person' and
           trigger.payload_json.after.top_score > 0.90 }}
    - condition: time
      after: "08:00:00"
      before: "23:00:00"
    - condition: state
      entity_id: lock.front_door_lock
      state: "locked"
  action:
    - service: mqtt.publish
      data:
        topic: "home/door/lock/cmd"
        payload: "UNLOCK"
        qos: 1
        retain: false
    - service: notify.telegram
      data:
        message: "Door unlocked via face recognition"
  mode: single
```

> Adjust the topic and payload_json path to match your actual Double-Take MQTT output. The structure varies by Double-Take version.

---

## Auto-Lock After Unlock

Automatically re-lock the door a set number of minutes after it was unlocked via any method.

```yaml
- alias: Auto-Lock Door After 5 Minutes
  description: Re-lock the door 5 minutes after it was unlocked
  trigger:
    - platform: state
      entity_id: lock.front_door_lock
      to: "unlocked"
      for:
        minutes: 5
  condition: []
  action:
    - service: lock.lock
      target:
        entity_id: lock.front_door_lock
    - service: notify.telegram
      data:
        message: "Door auto-locked after 5 minutes"
  mode: single
```

---

## Notify on Unauthorized RFID Scan

Send a Telegram message (via HA notification) when an unauthorized card is presented. The ESP32 publishes to `home/door/event` with the prefix `UNAUTHORIZED`.

```yaml
- alias: Alert on Unauthorized RFID
  description: Notify when an unknown card is scanned
  trigger:
    - platform: mqtt
      topic: "home/door/event"
  condition:
    - condition: template
      value_template: "{{ 'UNAUTHORIZED' in trigger.payload }}"
  action:
    - service: notify.telegram
      data:
        message: "Unauthorized RFID scan: {{ trigger.payload }}"
  mode: queued
  max: 5
```

---

## Notify on MQTT Offline

Alert when the ESP32 goes offline (Last Will Testament).

```yaml
- alias: Alert Door Lock Offline
  description: Notify when the ESP32 goes offline
  trigger:
    - platform: mqtt
      topic: "home/door/lock/status"
      payload: "OFFLINE"
  action:
    - service: notify.telegram
      data:
        message: "WARNING: Front door lock went offline!"
  mode: single
```

---

## Tips

- Use `mode: single` for lock/unlock actions to prevent duplicate triggers.
- Add a `cooldown` or `last_triggered` condition if automations fire too frequently.
- Test each automation from **Developer Tools → Actions** before relying on it.

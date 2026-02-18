# Face Recognition Unlock

This optional feature uses Frigate (AI object detection) and Double-Take (face recognition) running inside Home Assistant to automatically unlock the door when a recognized person is detected in front of it.

---

## Prerequisites

- Home Assistant OS running on a machine with enough CPU/RAM (a modern mini PC or a PC with at least 4 GB RAM is recommended).
- An IP camera with an RTSP stream pointed at the door.
- The MQTT lock entity already working (see `docs/home_assistant.md`).

---

## 1. Install Frigate

### Via HACS (recommended)

1. Install [HACS](https://hacs.xyz) in Home Assistant.
2. Add the Frigate HACS integration for the HA frontend cards.

### Frigate Add-on

1. In HA go to **Settings → Add-ons → Add-on Store → ⋮ → Repositories**.
2. Add: `https://github.com/blakeblackshear/frigate-hass-addons`
3. Install **Frigate** (full or NVR version).
4. Configure the add-on with your camera's RTSP URL:

```yaml
cameras:
  front_door:
    ffmpeg:
      inputs:
        - path: rtsp://user:pass@192.168.1.XXX:554/stream
          roles:
            - detect
            - record
    detect:
      width: 1280
      height: 720
      fps: 5
    zones:
      door_zone:
        coordinates: 100,720,1180,720,1180,200,100,200
```

Adjust `coordinates` to define a polygon around the area directly in front of your door.

5. Start Frigate and verify the camera stream appears in the Frigate UI.

---

## 2. Install Double-Take

1. In the Add-on Store, add the repository: `https://github.com/jakowenko/double-take`
2. Install **Double-Take**.
3. Configure it to use a face engine. Example using **CompreFace** (free, self-hosted):

```yaml
frigate:
  url: http://localhost:5000

compreface:
  url: http://localhost:8000
  det_prob_threshold: 0.8

mqtt:
  host: localhost
  username: mqtt_user
  password: your_mqtt_password
```

4. Start Double-Take and open its UI.

---

## 3. Train Your Face

1. In the Double-Take UI, go to **Recognize**.
2. Create a person named `owner` (use your actual name, but update the automation to match).
3. Upload 15–30 clear photos of your face from various angles and lighting conditions.
4. Double-Take will train the face engine automatically.

---

## 4. Connect Frigate to Double-Take

Double-Take listens for Frigate MQTT events automatically when both are on the same broker. Every time Frigate detects a person in any camera, Double-Take will attempt to recognize the face.

Verify by walking in front of the camera and checking the Double-Take UI for recognition events.

---

## 5. Create the Unlock Automation

See `docs/automations.md` for the full automation YAML.

The high-level logic:
- Trigger: Double-Take publishes a recognition event via MQTT.
- Condition: confidence above 90% AND time is within allowed hours.
- Action: publish `UNLOCK` to `home/door/lock/cmd`.

---

## Notes and Limitations

- Face recognition adds latency (typically 1–3 seconds from detection to unlock).
- Accuracy depends on camera quality, lighting, and number of training photos.
- Set a high confidence threshold (90%+) to avoid false unlocks.
- Consider adding a time-of-day condition so the door cannot auto-unlock at night.
- This is an additive access method – RFID, Telegram, and HA control still work independently.

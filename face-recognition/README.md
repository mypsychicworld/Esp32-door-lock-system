# Facial Recognition Unlock (Frigate + Double-Take + DeepStack)

This module adds optional face recognition to the smart door lock system.
It communicates purely over MQTT and has no dependency on the core lock firmware.

---

## Prerequisites

- A running Home Assistant instance with the MQTT integration
- Frigate installed and working with your RTSP camera
- Docker (or another container runtime) for DeepStack
- Double-Take installed and connected to Frigate

---

## Components

| Component | Role |
|-----------|------|
| **Frigate** | Detects people in a camera zone, publishes events over MQTT |
| **DeepStack** | Local face recognition API running in Docker |
| **Double-Take** | Connects Frigate and DeepStack, manages training, exposes HA sensors |
| **Home Assistant** | Runs the automation that publishes `UNLOCK` over MQTT |
| **ESP32 lock** | Subscribes to `home/door/lock/cmd`, controls relay |

---

## Flow

1. Frigate detects a person in the `door_zone` of the `doorbell` camera
2. Double-Take receives the event, grabs snapshots from Frigate
3. DeepStack returns a face match with confidence score
4. Double-Take updates HA sensor (e.g. `sensor.double_take_owner`)
5. HA automation fires when confidence ≥ 60%
6. HA publishes `UNLOCK` to `home/door/lock/cmd`
7. ESP32 receives the command and unlocks the door

---

## Files

| File | Description |
|------|-------------|
| `frigate/config.example.yml` | Example Frigate NVR config with zone |
| `double-take/config.example.yml` | Example Double-Take config |
| `deepstack/docker-run-example.sh` | Example DeepStack Docker run command |
| `home-assistant/automation.face_unlock.example.yaml` | HA unlock automation |

---

## Setup Steps

1. Copy each `*.example.*` file, remove `.example` from the name
2. Replace all placeholder values (IPs, credentials, camera URL, person names)
3. Start DeepStack using the Docker command
4. Configure Frigate with your camera RTSP stream and zone coordinates
5. Configure Double-Take pointing at Frigate and DeepStack
6. Train faces in Double-Take UI (15–30 photos per person)
7. Copy the HA automation and adjust entity IDs
8. Reload HA automations and test by walking in front of the camera

---

## Training Tips

- Use 15–30 clear photos per person
- Include front, left side, right side angles
- Vary lighting conditions
- Photos should be at least 200px wide with no motion blur
- Test with the live camera before relying on it for access

---

## Security Notes

- Set confidence threshold to 60% minimum; raise it if you see false positives
- Use time-of-day conditions in the automation (e.g. 8am–11pm only)
- Monitor Double-Take logs for unexpected matches
- Never commit real passwords or internal IPs to public repos

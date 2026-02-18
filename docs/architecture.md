# System Architecture

## Overview

The ESP32 acts as the central controller. Every control path—RFID, Telegram, Alexa, and Home Assistant—ultimately issues a lock or unlock command to the ESP32, which drives the relay.

```
┌─────────────────────────────────────────────────────────────┐
│                        ESP32                                │
│                                                             │
│  ┌──────────┐  ┌──────────┐  ┌──────────┐  ┌───────────┐  │
│  │   RFID   │  │ Telegram │  │  Alexa   │  │   MQTT    │  │
│  │  reader  │  │   bot    │  │ (Sinric) │  │ (HA cmd)  │  │
│  └────┬─────┘  └────┬─────┘  └────┬─────┘  └─────┬─────┘  │
│       └─────────────┴─────────────┴──────────────┘        │
│                          │                                  │
│                   lockDoor() / unlockDoor()                 │
│                          │                                  │
│                    ┌─────▼──────┐                           │
│                    │   Relay    │                           │
│                    └─────┬──────┘                           │
└──────────────────────────┼──────────────────────────────────┘
                           │
                    ┌──────▼──────┐
                    │  Door lock  │
                    └─────────────┘
```

---

## Communication Flows

### RFID Access

```
Card tap → MFRC522 reads UID → ESP32 checks users[]
  → authorized: toggle lock state
  → blocked:    Telegram alert + MQTT event
  → unknown:    Telegram alert + MQTT event
```

### Telegram Commands

```
User sends /lock or /unlock → Telegram servers → ESP32 polls bot
  → verified CHAT_ID: execute command
  → unknown chat:     "Unauthorized" reply
```

### Alexa / Sinric Pro

```
"Alexa, lock the door" → Amazon → Sinric Pro cloud
  → WebSocket → ESP32 onAlexaLockStateChange()
  → lockDoor() / unlockDoor()
```

### Home Assistant / MQTT

```
HA lock entity toggled → Mosquitto broker → ESP32 subscribes to cmd topic
  → lockDoor() / unlockDoor() → ESP32 publishes state back → HA updates
```

### Face Recognition (optional)

```
Camera RTSP stream → Frigate (object detection) → person in door_zone
  → Double-Take (face recognition) → owner matched
  → HA automation → mqtt.publish UNLOCK → ESP32 → relay
```

---

## MQTT Topics

| Topic                    | Direction       | Payload           | Retain |
|--------------------------|-----------------|-------------------|--------|
| `home/door/lock/state`   | ESP32 → HA      | `LOCKED/UNLOCKED` | yes    |
| `home/door/lock/cmd`     | HA → ESP32      | `LOCK/UNLOCK`     | yes    |
| `home/door/event`        | ESP32 → HA      | human-readable string | no |
| `home/door/lock/status`  | ESP32 → broker  | `ONLINE/OFFLINE`  | yes    |

---

## State Machine

```
          ┌──────────────────────────────────────────────────────┐
          │                                                      │
          ▼                                                      │
   ┌─────────────┐   lock command (RFID/Telegram/Alexa/MQTT)    │
   │   LOCKED    │ ◄──────────────────────────────────────────── ┤
   │  GPIO5=HIGH │                                               │
   └──────┬──────┘                                               │
          │ unlock command                                       │
          ▼                                                      │
   ┌─────────────┐                                               │
   │  UNLOCKED   │ ──────────────────────────────────────────── ►┘
   │  GPIO5=LOW  │
   └─────────────┘
```

The relay is normally energized (HIGH = locked). On power loss the relay de-energizes, but the physical door lock determines fail-safe vs. fail-secure behavior depending on whether it is a normally-open or normally-closed solenoid.

# Hardware Guide

## Parts List

| Component               | Notes                                              |
|-------------------------|----------------------------------------------------|
| ESP32 Dev Module        | Any 38-pin variant works; 30-pin also fine         |
| MFRC522 RFID reader     | Operates at 3.3 V; do NOT connect to 5 V          |
| RFID cards / fobs       | 13.56 MHz Mifare Classic                           |
| 5 V relay module        | Single-channel, optocoupler-isolated preferred     |
| 12 V electric door lock | Solenoid or motorized; check fail-safe vs. fail-secure |
| 12 V power supply       | 2 A minimum recommended                           |
| DC-DC buck converter    | 12 V → 5 V for ESP32 if powering from same PSU    |
| Jumper wires            | Male-to-male and male-to-female                    |
| Breadboard              | Half-size or larger                                |
| USB cable               | Micro-USB or USB-C depending on ESP32 board        |

---

## Wiring – MFRC522 to ESP32

| MFRC522 Pin | ESP32 GPIO | Notes              |
|-------------|------------|--------------------|
| SDA (SS)    | GPIO 4     | Chip select        |
| SCK         | GPIO 14    | SPI clock          |
| MOSI        | GPIO 13    | SPI data out       |
| MISO        | GPIO 12    | SPI data in        |
| RST         | GPIO 2     | Reset              |
| 3.3V        | 3.3V       | Do NOT use 5V      |
| GND         | GND        |                    |

> **Important:** The MFRC522 is a 3.3 V device. Connecting it to 5 V will damage it.

---

## Wiring – Relay Module to ESP32

| Relay Pin | ESP32 / Power |
|-----------|--------------|
| IN        | GPIO 5       |
| VCC       | 5V           |
| GND       | GND          |

---

## Wiring – Relay to Door Lock

```
12V PSU +  ──────────────── Relay COM
Relay NO   ──────────────── Door Lock + (positive)
Door Lock – (negative) ──── 12V PSU –
```

- When GPIO 5 is **HIGH**, the relay coil energizes → COM connects to NO → 12V reaches the lock → door is **locked**.
- When GPIO 5 is **LOW**, the relay opens → no power to the lock → door is **unlocked**.

This assumes a normally-open (NO) electric strike that locks when powered. Swap NO for NC if your lock behavior is reversed.

---

## Power Considerations

- If running the ESP32 from the same 12 V supply as the lock, use a small DC-DC buck module to step down to 5 V for the ESP32.
- Keep ESP32 and relay grounds common.
- The relay coil draws ~60–80 mA at 5 V; ensure your supply can handle the combined load.
- A 12 V solenoid lock typically draws 500 mA–1 A. Check your lock's datasheet.

---

## Optional: IP Camera

Any RTSP-capable camera works with Frigate. Examples:

- Reolink RLC-510A (PoE, built-in AI)
- Dahua IPC-HDW2831T-AS
- Any Amcrest / Hikvision camera with RTSP enabled

Position the camera so it has a clear view of the area directly in front of the door at face height.

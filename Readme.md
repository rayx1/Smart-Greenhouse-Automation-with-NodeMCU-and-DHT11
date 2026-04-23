# Smart Greenhouse — Setup Guide

## Required Libraries (Arduino IDE → Manage Libraries)
| Library | Install name |
|---|---|
| DHT sensor library | `DHT sensor library` by Adafruit | or DHT118266 by AMD
| ArduinoJson | `ArduinoJson` by Benoit Blanchon |
| ESP8266 board support | Board Manager → `esp8266` by ESP8266 Community |

## Wiring

```
NodeMCU          Component
─────────────────────────────────────────────
3V3        →     DHT11 VCC  (pin 1)
D4 (GPIO2) →     DHT11 DATA (pin 2)  + 10kΩ pullup to 3V3
GND        →     DHT11 GND  (pin 4)

D5 (GPIO14) →    Relay IN1  (Fogger)
D6 (GPIO12) →    Relay IN2  (Ventilator)
VIN (5V)   →     Relay VCC
GND        →     Relay GND

Relay COM  →     12V power supply positive
Relay NO   →     Fogger / Ventilator positive
Fogger / Ventilator negative → 12V supply GND
```

> Use a 5V relay module with optocoupler for ESP8266 safety.
> Power fogger/ventilator from a separate 12V supply, NOT from NodeMCU.

## Steps
1. Open `greenhouse.ino` in Arduino IDE
2. Set your WiFi credentials at the top
3. Board: NodeMCU 1.0 (ESP-12E Module)
4. Upload speed: 115200
5. After upload, open Serial Monitor to get the IP address
6. Browse to `http://<IP>/` from any device on the same WiFi

## Web App Features
- **Live readings** — temperature & humidity refresh every 3 seconds
- **Auto mode** — fogger/vent toggled automatically by thresholds
- **Manual override** — press AUTO button to switch to MANUAL, then use toggle
- **Threshold config** — update trigger values without reflashing

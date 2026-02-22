# ESP8266 Emotion Robot

A small robot that shows animated eyes on an RGB OLED display, reacts to temperature and humidity with different moods, and turns its head within a 120° range. Built for **NodeMCU ESP8266** (or compatible).

![ESP8266](https://img.shields.io/badge/ESP8266-NodeMCU-blue) ![PlatformIO](https://img.shields.io/badge/PlatformIO-OK-green)

## Features

- **Animated eyes** (RoboEyes) with blinking, winking, and eye tracking following head movement
- **Temperature-based emotions**: eye color and expression change with ambient temperature (cold → tired, comfort → neutral, warm → curious, hot → angry)
- **120° head rotation** (virtual 30°–150°), no full 360° spin; frequent, visible movement
- **Humidity reaction**: sneeze animation when humidity is high (>80%)
- **Small events**: occasional fly that the robot “swats” at (eyes follow, then blink), look-around and look-up animations
- **Easter eggs**: special animations at 22°C (happy) and 42°C (“The Answer”)
- **Status bar**: temperature (°C) and humidity (%) shown at the bottom of the display

## Hardware

| Component        | Connection      | Pin  |
|-----------------|-----------------|------|
| **SSD1331** 96×64 RGB OLED (SPI) | CS, DC, RST, MOSI, SCLK | D8, D1, D2, D7, D5 |
| **DHT22** (temp/humidity)        | Data            | D6   |
| **360° continuous rotation servo** | Signal        | D4   |

### Wiring (SSD1331)

- **CS** → D8 (GPIO15)  
- **DC** → D1 (GPIO5)  
- **RST** → D2 (GPIO4)  
- **MOSI** → D7 (GPIO13)  
- **SCLK** → D5 (GPIO14)  
- **VCC** → 3.3 V  
- **GND** → GND  

DHT22 and servo: data/signal to D6 and D4 respectively; power as per their specs (3.3 V for DHT22, appropriate supply for the servo).

## Requirements

- [PlatformIO](https://platformio.org/) (CLI or IDE extension)
- Board: **NodeMCU ESP8266** (or compatible ESP8266 with enough RAM for the framebuffer)

## Dependencies

Declared in `platformio.ini`:

- Adafruit SSD1331 OLED driver  
- Adafruit GFX  
- Adafruit BusIO  
- Adafruit DHT sensor library  
- Adafruit Unified Sensor  

The **RoboEyes** driver is included in this repo under `lib/RoboEyes` (FluxGarage RoboEyes).

## Build & Upload

```bash
# Clone (or open) the project, then:
cd robot
pio run
pio run -t upload
```

Monitor at 115200 baud:

```bash
pio device monitor -b 115200
```

## Project structure

```
robot/
├── platformio.ini
├── README.md
├── src/
│   └── main.cpp
└── lib/
    └── RoboEyes/
        └── FluxGarage_RoboEyes.h
```

## License

Code in this repository is provided as-is. Check the Adafruit and FluxGarage libraries for their respective licenses if you redistribute.

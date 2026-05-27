# ESPHome Sabiana Heater Component

ESPHome external component for direct BLE control of Sabiana/Arbonia fan coil units and rooftop ventilation units.

Tested with: Carisma Fly, Whisper CFF-ECM, Skystar, Atlas, ENY-SHP series.

## How it works

The ESP32 connects directly to your Sabiana heater via Bluetooth Low Energy. No cloud, no WiFi module needed on the heater. The ESP32 acts as a BLE-to-WiFi bridge, making the heater fully controllable from Home Assistant.

```
ESP32 ──BLE──▶ Sabiana Heater
  │
  ├── WiFi ──▶ Home Assistant (auto-discovered as climate entity)
```

## Features

| Feature | HA Entity |
|---|---|
| On/Off | `climate` mode: off / heat / cool / auto / fan_only |
| Temperature | target_temperature, current_temperature |
| Fan speed | off / low / medium / high / auto |
| Night mode | preset: sleep |
| Timer | preset: activity |
| Step | 0.5 °C |

## Requirements

- **ESP32** board (ESP32-C3, ESP32-S3 also work)
- **ESPHome** 2024.6.0 or newer
- Sabiana heater with BLE module (models with display: 5000/500D/5020/5025/5400 series)

## Installation

### 1. Find your heater's MAC address

The heater advertises with these names: **SVET**, **SVEV**, **SVBT**, **SVBA**.

**Method A — Phone app (easiest):**
Use **nRF Connect** (Android/iOS), scan for devices, look for SVET/SVEV/SVBT/SVBA.

**Method B — Command line:**
```bash
sudo hcitool lescan
# Look for: SVET, SVEV, SVBT, SVBA
```

### 2. Create your ESPHome YAML

```yaml
external_components:
  - source: github://YOUR_GITHUB_USER/esphome-sabiana
    components: [sabiana]

esp32_ble_tracker:

climate:
  - platform: sabiana
    mac_address: "AA:BB:CC:DD:EE:FF"
    name: "Living Room Heater"
    update_interval: 30s
```

### 3. Flash

```bash
esphome run heater.yaml
```

Or use the ESPHome Dashboard in Home Assistant.

### 4. Home Assistant

The climate entity is auto-discovered. No additional configuration needed.

## Configuration

| Option | Default | Description |
|---|---|---|
| `mac_address` | **required** | Heater's BLE MAC address |
| `name` | required | Display name |
| `update_interval` | `30s` | Polling interval for status updates |
| `id` | optional | ESPHome component ID |

## Protocol details

This component implements the reverse-engineered Sabiana BLE protocol:

- **Service UUID:** `3350091a-ccc4-7799-994a-67623d4bffdc`
- **Characteristic UUID:** `ed751d41-3a1b-f9a8-7342-c3e145e4b6bd`
- **MTU:** 100 bytes
- **Write format:** `[0x06, len, 0x00, payload...]`
- **Commands:** Hex-encoded Modbus-RTU-like protocol over BLE GATT

Based on decompiled app version 1.8.07 (`it.sabiana.cloud.wm`).

## Troubleshooting

### Heater not found
- Make sure the heater is powered and its BLE module is active
- Try bringing the ESP32 closer to the heater
- Check that no other device (phone, tablet) is connected to the heater via BLE

### Connection drops
- BLE range is typically 5-10m with walls. Place ESP32 within range
- Try enabling `wifi.power_save_mode: none` on the ESP32
- Increase logging: `logger.level: VERY_VERBOSE`

### Wrong temperature
- The heater reports temperature /10, step is 0.5°C. Some rounding may occur
- Check `logger.level: DEBUG` to see raw hex data

## License

MIT

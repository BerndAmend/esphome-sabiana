#include "sabiana_climate.h"

#include "esphome/core/log.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace esphome {
namespace sabiana {

using climate::ClimateMode;
using climate::ClimateFanMode;
using climate::ClimatePreset;

// ═══════════════════════════════════════════════════════════════════════════════
// Hex Protocol Utilities (port of JavaScript "G" class)
// ═══════════════════════════════════════════════════════════════════════════════

std::string get_raw(const std::string &hex, int pos) {
  int start = (pos - 1) * 4;
  if (start < 0 || start + 4 > (int)hex.length())
    return "0000";
  return hex.substr(start, 4);
}

std::string set_raw(const std::string &hex, int pos, const std::string &val) {
  std::string result = hex;
  int start = (pos - 1) * 4;
  std::string v = val;
  std::transform(v.begin(), v.end(), v.begin(), ::toupper);
  while (v.length() < 4) v = "0" + v;
  if (start >= 0 && start + 4 <= (int)result.length())
    result.replace(start, 4, v);
  return result;
}

int16_t get_int(const std::string &hex, int pos) {
  std::string raw = get_raw(hex, pos);
  int32_t v = (int32_t)strtol(raw.c_str(), nullptr, 16);
  return modulo((int16_t)v);
}

std::string set_int(const std::string &hex, int pos, int16_t val) {
  uint16_t v = (uint16_t)modulo_inverso(val);
  char buf[8];
  snprintf(buf, sizeof(buf), "%04X", v);
  return set_raw(hex, pos, std::string(buf));
}

float get_double(const std::string &hex, int pos) {
  return get_int(hex, pos) / 10.0f;
}

std::string set_double(const std::string &hex, int pos, float val) {
  return set_int(hex, pos, (int16_t)std::round(val * 10.0f));
}

uint8_t get_int_h(const std::string &hex, int pos) {
  std::string raw = get_raw(hex, pos);
  return (uint8_t)strtol(raw.substr(0, 2).c_str(), nullptr, 16);
}

uint8_t get_int_l(const std::string &hex, int pos) {
  std::string raw = get_raw(hex, pos);
  return (uint8_t)strtol(raw.substr(2, 2).c_str(), nullptr, 16);
}

int16_t modulo(int16_t val) {
  return val >= 32768 ? val - 65536 : val;
}

int16_t modulo_inverso(int16_t val) {
  if (val < 0) val += 65536;
  return val;
}

std::string reverse_string(const std::string &s) {
  std::string r = s;
  std::reverse(r.begin(), r.end());
  return r;
}

std::array<bool, 16> get_bit_to_bit_ok(const std::string &hex, int pos) {
  std::array<bool, 16> bits{};
  uint8_t h = get_int_h(hex, pos);
  uint8_t l = get_int_l(hex, pos);

  char buf[16];
  snprintf(buf, sizeof(buf), "%08d%08d",
           (h >> 7) & 1, (h >> 6) & 1, (h >> 5) & 1, (h >> 4) & 1,
           (h >> 3) & 1, (h >> 2) & 1, (h >> 1) & 1, (h >> 0) & 1,
           (l >> 7) & 1, (l >> 6) & 1, (l >> 5) & 1, (l >> 4) & 1,
           (l >> 3) & 1, (l >> 2) & 1, (l >> 1) & 1, (l >> 0) & 1);

  // Build binary strings like the JS impl
  std::string bin_l;
  std::string bin_h;
  for (int i = 7; i >= 0; i--) {
    bin_h += ((h >> i) & 1) ? '1' : '0';
    bin_l += ((l >> i) & 1) ? '1' : '0';
  }

  std::string combined = reverse_string(bin_l) + reverse_string(bin_h);

  for (int i = 0; i < 16 && i < (int)combined.length(); i++) {
    bits[i] = (combined[i] == '1');
  }

  return bits;
}

std::string set_bit_to_bit_ok(const std::array<bool, 16> &bits) {
  uint16_t result = 0;
  for (int i = 0; i < 16; i++) {
    if (bits[i])
      result |= (1 << i);
  }
  char buf[8];
  snprintf(buf, sizeof(buf), "%04X", result);
  return std::string(buf);
}

// Build the 20-char (10-byte) command data hex string
std::string encode_command_data(bool on, uint8_t mode, uint8_t fan,
                                 float set_point, uint8_t flap,
                                 bool flap_present, bool night_mode,
                                 bool timer_on) {
  std::string data = "00000000000000000000";  // 10 words = 20 hex chars

  // Position 1: ON/OFF + MODE + FAN
  // on ? mode + 256*fan : 4 + 256*fan
  uint16_t word1;
  if (on) {
    word1 = mode + fan * 256;
  } else {
    word1 = 4 + fan * 256;
  }
  char buf1[8];
  snprintf(buf1, sizeof(buf1), "%04X", word1);
  data = set_raw(data, 1, std::string(buf1));

  // Position 2: Temperature setpoint (x10)
  int16_t set_int = (int16_t)std::round(set_point * 10.0f);
  char buf2[8];
  snprintf(buf2, sizeof(buf2), "%04X", (uint16_t)modulo_inverso(set_int));
  data = set_raw(data, 2, std::string(buf2));

  // Position 3: Flap position
  if (flap_present) {
    uint16_t flap_word = 1 + flap * 256;
    char buf3[8];
    snprintf(buf3, sizeof(buf3), "%04X", flap_word);
    data = set_raw(data, 3, std::string(buf3));
  } else {
    data = set_raw(data, 3, "FF00");
  }

  // Position 4: Day-of-week/hours/minutes - use FFFF for cloud mode
  data = set_raw(data, 4, "FFFF");

  // Position 5: Timer + night mode flags
  std::array<bool, 16> opts{};
  opts[0] = timer_on;
  opts[1] = night_mode;
  data = set_raw(data, 5, set_bit_to_bit_ok(opts));

  return data;
}

// Build full BLE command payload (CMD_PREFIX + data_words)
std::vector<uint8_t> build_ble_payload(const std::string &data_hex) {
  std::vector<uint8_t> payload;

  // CMD_PREFIX (7 bytes) + data (10 bytes)
  payload.insert(payload.end(), CMD_PREFIX.begin(), CMD_PREFIX.end());

  for (int i = 1; i <= CMD_DATA_WORDS; i++) {
    std::string word = get_raw(data_hex, i);
    uint16_t val = (uint16_t)strtol(word.c_str(), nullptr, 16);
    payload.push_back((uint8_t)((val >> 8) & 0xFF));
    payload.push_back((uint8_t)(val & 0xFF));
  }

  return payload;
}

// Wrap payload with BLE header: [0x06, len, 0x00, ...payload]
std::vector<uint8_t> wrap_ble_write(const std::vector<uint8_t> &payload) {
  std::vector<uint8_t> pkt;
  pkt.push_back(BLE_HEADER_BYTE0);
  pkt.push_back((uint8_t)payload.size());
  pkt.push_back(BLE_HEADER_BYTE2);
  pkt.insert(pkt.end(), payload.begin(), payload.end());
  return pkt;
}

// ═══════════════════════════════════════════════════════════════════════════════
// Status Decoder
// ═══════════════════════════════════════════════════════════════════════════════

DeviceStatus decode_status(const std::string &hex) {
  DeviceStatus s{};

  // Validate
  if (hex.length() < STATUS_MIN_LEN) {
    ESP_LOGW(TAG, "Status hex too short: %d chars", hex.length());
    return s;
  }
  if (hex[0] != STATUS_PREFIX || hex[1] != STATUS_PREFIX2) {
    ESP_LOGW(TAG, "Invalid status prefix: %s", hex.substr(0, 4).c_str());
    return s;
  }
  if (hex.find("999999") == 0 || hex.find("0000000000000000") == 0) {
    ESP_LOGW(TAG, "Invalid status data (all 9s or all 0s)");
    return s;
  }

  s.valid = true;

  // Word 1: controller model
  s.controller_model = get_raw(hex, 1);

  // Word 2: firmware version
  s.fw_version = std::to_string(get_int_h(hex, 2)) + "." +
                 (get_int_l(hex, 2) < 10 ? "0" : "") +
                 std::to_string(get_int_l(hex, 2));

  // Word 3: mode (lo byte) + fan (hi byte)
  s.mode = get_int_l(hex, 3);
  s.fan = get_int_h(hex, 3);

  // Word 4: flags (bitfield)
  auto flags = get_bit_to_bit_ok(hex, 4);
  s.on = flags[0];
  // flags[1] = requestThermo
  s.auto_available = flags[2];
  // flags[3] = IAQ present (V5)
  // flags[4] = T2 present
  // flags[5] = T3 present
  // flags[6] (V1) = reserved
  s.night_mode = flags[7];
  // flags[8] = inRemoteOnOff (inverted)
  // flags[9] = inRemoteSeason
  // flags[10] = pump/LNA/LNC
  s.resistance_on = flags[11];
  s.timer_on = flags[12];
  // flags[13] = underSabianet
  // flags[14] = inWindowOpenMode
  // flags[15] = reserved

  // Word 5: flap
  uint8_t flap_low = get_int_l(hex, 5);
  s.flap_present = (flap_low > 0);
  if (s.flap_present) {
    s.flap_position = get_int_h(hex, 5);
  }

  // Word 6: T1 (ambient temperature)
  s.T1 = get_double(hex, 6);

  // Word 7: setPointSummer
  s.set_summer = get_double(hex, 7);

  // Word 8: setPointWinter
  s.set_winter = get_double(hex, 8);

  // Word 9: setPointAuto
  s.set_auto = get_double(hex, 9);

  // Current active setpoint based on mode
  switch (s.mode) {
    case MODE_SUMMER:
      s.set_point = s.set_summer;
      break;
    case MODE_WINTER:
      s.set_point = s.set_winter;
      break;
    case MODE_AUTO:
      s.set_point = s.set_auto;
      break;
    default:
      s.set_point = 0;
      break;
  }

  // Word 10-11: ranges (value + 100 then /10)
  int16_t rls = get_int_l(hex, 10);
  s.range_low_summer = (rls + 100) / 10.0f;
  int16_t rhs = get_int_h(hex, 10);
  s.range_high_summer = (rhs + 100) / 10.0f;

  int16_t rlw = get_int_l(hex, 11);
  s.range_low_winter = (rlw + 100) / 10.0f;
  int16_t rhw = get_int_h(hex, 11);
  s.range_high_winter = (rhw + 100) / 10.0f;

  // Word 12: rangeAuto
  s.range_auto = get_double(hex, 12);

  // Word 13: alarm flags
  auto alarm_flags = get_bit_to_bit_ok(hex, 13);
  s.alarms = alarm_flags;
  for (auto a : alarm_flags) {
    if (a) {
      s.has_alarm = true;
      break;
    }
  }

  // Word 15: ESP firmware version
  s.fw_version_est = std::to_string(get_int_h(hex, 15)) + "." +
                     (get_int_l(hex, 15) < 10 ? "0" : "") +
                     std::to_string(get_int_l(hex, 15));

  ESP_LOGD(TAG, "Status: on=%d mode=%d fan=%d T1=%.1f set=%.1f night=%d timer=%d",
           s.on, s.mode, s.fan, s.T1, s.set_point, s.night_mode, s.timer_on);

  return s;
}

// ═══════════════════════════════════════════════════════════════════════════════
// SabianaClimate Implementation
// ═══════════════════════════════════════════════════════════════════════════════

void SabianaClimate::setup() {
  ESP_LOGCONFIG(TAG, "Setting up SabianaClimate...");
  this->traits();
}

void SabianaClimate::dump_config() {
  ESP_LOGCONFIG(TAG, "Sabiana Climate:");
  ESP_LOGCONFIG(TAG, "  Update interval: %u ms", this->update_interval_ms_);
  if (this->parent_) {
    ESP_LOGCONFIG(TAG, "  BLE MAC: %s", this->get_parent()->address_str().c_str());
  }
  ESP_LOGCONFIG(TAG, "  Service UUID: %s", SERVICE_UUID.c_str());
  ESP_LOGCONFIG(TAG, "  Characteristic UUID: %s", CHARACTERISTIC_UUID.c_str());
}

climate::ClimateTraits SabianaClimate::traits() {
  auto traits = climate::ClimateTraits();

  traits.set_supports_current_temperature(true);
  traits.set_supports_two_point_target_temperature(false);
  traits.set_supports_action(false);

  traits.set_supported_modes({
    ClimateMode::CLIMATE_MODE_OFF,
    ClimateMode::CLIMATE_MODE_COOL,
    ClimateMode::CLIMATE_MODE_HEAT,
    ClimateMode::CLIMATE_MODE_HEAT_COOL,
    ClimateMode::CLIMATE_MODE_FAN_ONLY,
  });

  traits.set_supported_fan_modes({
    ClimateFanMode::CLIMATE_FAN_OFF,
    ClimateFanMode::CLIMATE_FAN_LOW,
    ClimateFanMode::CLIMATE_FAN_MEDIUM,
    ClimateFanMode::CLIMATE_FAN_HIGH,
    ClimateFanMode::CLIMATE_FAN_AUTO,
  });

  traits.set_supported_presets({
    ClimatePreset::CLIMATE_PRESET_NONE,
    ClimatePreset::CLIMATE_PRESET_SLEEP,     // night mode
    ClimatePreset::CLIMATE_PRESET_ACTIVITY,  // timer
  });

  // Temperature range: default, will be updated from device
  traits.set_visual_min_temperature(5.0f);
  traits.set_visual_max_temperature(35.0f);
  traits.set_visual_target_temperature_step(0.5f);
  traits.set_visual_current_temperature_step(0.1f);

  return traits;
}

void SabianaClimate::control(const climate::ClimateCall &call) {
  bool changed = false;

  if (call.get_mode().has_value()) {
    auto ha_mode = *call.get_mode();
    bool mode_changed = false;
    uint8_t new_mode = this->current_status_.mode;

    switch (ha_mode) {
      case ClimateMode::CLIMATE_MODE_OFF:
        if (this->current_status_.on) {
          this->current_status_.on = false;
          changed = true;
        }
        break;
      case ClimateMode::CLIMATE_MODE_COOL:
        if (!this->current_status_.on || this->current_status_.mode != MODE_SUMMER) {
          this->current_status_.on = true;
          new_mode = MODE_SUMMER;
          mode_changed = true;
          changed = true;
        }
        break;
      case ClimateMode::CLIMATE_MODE_HEAT:
        if (!this->current_status_.on || this->current_status_.mode != MODE_WINTER) {
          this->current_status_.on = true;
          new_mode = MODE_WINTER;
          mode_changed = true;
          changed = true;
        }
        break;
      case ClimateMode::CLIMATE_MODE_HEAT_COOL:
        if (!this->current_status_.on || this->current_status_.mode != MODE_AUTO) {
          this->current_status_.on = true;
          new_mode = MODE_AUTO;
          mode_changed = true;
          changed = true;
        }
        break;
      case ClimateMode::CLIMATE_MODE_FAN_ONLY:
        if (!this->current_status_.on || this->current_status_.mode != MODE_FAN_ONLY) {
          this->current_status_.on = true;
          new_mode = MODE_FAN_ONLY;
          mode_changed = true;
          changed = true;
        }
        break;
      default:
        break;
    }

    // When mode changes without explicit temperature, use the
    // mode-specific stored setpoint from the last status read
    if (mode_changed) {
      this->current_status_.mode = new_mode;
      if (!call.get_target_temperature().has_value()) {
        switch (new_mode) {
          case MODE_SUMMER: this->current_status_.set_point = this->current_status_.set_summer; break;
          case MODE_WINTER: this->current_status_.set_point = this->current_status_.set_winter; break;
          case MODE_AUTO:   this->current_status_.set_point = this->current_status_.set_auto; break;
          default: break;
        }
      }
    }
  }

  if (call.get_target_temperature().has_value()) {
    float t = *call.get_target_temperature();
    if (std::abs(this->current_status_.set_point - t) > 0.05f) {
      this->current_status_.set_point = t;
      changed = true;
    }
  }

  if (call.get_fan_mode().has_value()) {
    auto ha_fan = *call.get_fan_mode();
    uint8_t fan = FAN_AUTO;
    if (ha_fan == ClimateFanMode::CLIMATE_FAN_OFF) fan = FAN_OFF;
    else if (ha_fan == ClimateFanMode::CLIMATE_FAN_LOW) fan = FAN_MIN;
    else if (ha_fan == ClimateFanMode::CLIMATE_FAN_MEDIUM) fan = FAN_MED;
    else if (ha_fan == ClimateFanMode::CLIMATE_FAN_HIGH) fan = FAN_MAX;
    else if (ha_fan == ClimateFanMode::CLIMATE_FAN_AUTO) fan = FAN_AUTO;

    if (this->current_status_.fan != fan) {
      this->current_status_.fan = fan;
      changed = true;
    }
  }

  if (call.get_preset().has_value()) {
    auto preset = *call.get_preset();
    if (preset == ClimatePreset::CLIMATE_PRESET_SLEEP) {
      this->current_status_.night_mode = true;
      changed = true;
    } else if (preset == ClimatePreset::CLIMATE_PRESET_ACTIVITY) {
      this->current_status_.timer_on = true;
      changed = true;
    } else {
      this->current_status_.night_mode = false;
      this->current_status_.timer_on = false;
      changed = true;
    }
  }

  if (changed) {
    this->pending_control_ = true;
    this->send_control_command();
  }
}

void SabianaClimate::send_control_command() {
  if (this->char_handle_ == 0) {
    ESP_LOGW(TAG, "Cannot send command: characteristic not found yet");
    return;
  }

  std::string data_hex = encode_command_data(
      this->current_status_.on,
      this->current_status_.mode,
      this->current_status_.fan,
      this->current_status_.set_point,
      this->current_status_.flap_position,
      this->current_status_.flap_present,
      this->current_status_.night_mode,
      this->current_status_.timer_on);

  ESP_LOGD(TAG, "Sending command: data=%s", data_hex.c_str());

  auto payload = build_ble_payload(data_hex);
  auto pkt = wrap_ble_write(payload);

  std::string hex_dump;
  for (auto b : pkt) {
    char buf[4];
    snprintf(buf, sizeof(buf), "%02X", b);
    hex_dump += buf;
  }
  ESP_LOGD(TAG, "BLE write hex: %s", hex_dump.c_str());

  this->write_command(pkt);
  this->pending_control_ = false;
}

void SabianaClimate::write_command(const std::vector<uint8_t> &payload) {
  if (this->char_handle_ == 0)
    return;

  esp_err_t err = esp_ble_gattc_write_char(
      this->get_parent()->get_gattc_if(),
      this->get_parent()->get_conn_id(),
      this->char_handle_,
      payload.size(),
      const_cast<uint8_t *>(payload.data()),
      ESP_GATT_WRITE_TYPE_NO_RSP,
      ESP_GATT_AUTH_REQ_NONE);

  if (err != ESP_OK) {
    ESP_LOGW(TAG, "BLE write failed: %s", esp_err_to_name(err));
  }
}

void SabianaClimate::send_init_command() {
  ESP_LOGI(TAG, "Sending init/connect command...");
  this->write_command(wrap_ble_write(CMD_CONNECT));
  this->init_cmd_sent_ = true;
}

// ═══════════════════════════════════════════════════════════════════════════════
// BLE Event Handler
// ═══════════════════════════════════════════════════════════════════════════════

void SabianaClimate::gattc_event_handler(esp_gattc_cb_event_t event,
                                           esp_gatt_if_t gattc_if,
                                           esp_ble_gattc_cb_param_t *param) {
  switch (event) {
    case ESP_GATTC_OPEN_EVT: {
      ESP_LOGD(TAG, "BLE connected");
      this->init_cmd_sent_ = false;
      this->notifications_enabled_ = false;
      break;
    }

    case ESP_GATTC_DISCONNECT_EVT: {
      ESP_LOGW(TAG, "BLE disconnected, reason: %d", param->disconnect.reason);
      this->service_handle_ = 0;
      this->char_handle_ = 0;
      this->init_cmd_sent_ = false;
      this->notifications_enabled_ = false;
      break;
    }

    case ESP_GATTC_SEARCH_CMPL_EVT: {
      // Services discovered, find our characteristic
      this->char_handle_ = 0;

      // Iterate all services
      uint16_t srvc_offset = 0;
      bool found = false;
      while (!found) {
        esp_gattc_service_elem_t srvc;
        uint16_t count = 1;
        esp_err_t err = esp_ble_gattc_get_service(
            this->get_parent()->get_gattc_if(),
            this->get_parent()->get_conn_id(),
            nullptr, &srvc, &count, srvc_offset);

        if (err != ESP_OK || count == 0)
          break;

        // Iterate all characteristics in this service
        uint16_t char_offset = 0;
        while (!found) {
          esp_gattc_char_elem_t ch;
          count = 1;
          err = esp_ble_gattc_get_all_char(
              this->get_parent()->get_gattc_if(),
              this->get_parent()->get_conn_id(),
              srvc.start_handle, srvc.end_handle,
              &ch, &count, char_offset);

          if (err != ESP_OK || count == 0)
            break;

          if (ch.uuid.len == ESP_UUID_LEN_128) {
            uint8_t *u = ch.uuid.uuid.uuid128;
            // ESP32 stores UUID bytes in little-endian order.
            // u[15]..u[0] gives the standard big-endian UUID string.
            char flat[33];
            snprintf(flat, sizeof(flat),
                     "%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x",
                     u[15], u[14], u[13], u[12], u[11], u[10], u[9], u[8],
                     u[7], u[6], u[5], u[4], u[3], u[2], u[1], u[0]);

            ESP_LOGD(TAG, "Char found: handle=0x%04X uuid=%s", ch.char_handle, flat);

            if (strncmp(flat, "ed751d413a1bf9a87342c3e145e4b6bd", 32) == 0) {
              this->char_handle_ = ch.char_handle;
              this->service_handle_ = srvc.start_handle;
              ESP_LOGI(TAG, "Found Sabiana char at handle 0x%04X (svc 0x%04X-0x%04X)",
                       this->char_handle_, srvc.start_handle, srvc.end_handle);
              found = true;
              break;
            }
          }

          char_offset = ch.char_handle + 1;
        }

        srvc_offset = srvc.end_handle + 1;
      }

      if (this->char_handle_ != 0) {
        this->send_init_command();
      } else {
        ESP_LOGW(TAG, "Sabiana characteristic not found on device");
      }
      break;
    }

    case ESP_GATTC_WRITE_CHAR_EVT: {
      if (param->write.status == ESP_GATT_OK) {
        ESP_LOGD(TAG, "Write OK");

        if (!this->notifications_enabled_) {
          // After init command, enable notifications
          esp_err_t err = esp_ble_gattc_register_for_notify(
              this->get_parent()->get_gattc_if(),
              this->get_parent()->get_remote_bda(),
              this->char_handle_);

          if (err != ESP_OK) {
            ESP_LOGW(TAG, "Failed to register for notifications: %s", esp_err_to_name(err));
          } else {
            ESP_LOGI(TAG, "Registered for notifications");
            this->notifications_enabled_ = true;
          }
        }
      } else {
        ESP_LOGW(TAG, "Write failed, status: %d", param->write.status);
      }
      break;
    }

    case ESP_GATTC_REG_FOR_NOTIFY_EVT: {
      // After registration, we'll get notified
      ESP_LOGD(TAG, "Notification registration confirmed");
      break;
    }

    case ESP_GATTC_NOTIFY_EVT: {
      // Notification received - this is the main status data
      std::string hex;
      for (uint16_t i = 0; i < param->notify.value_len; i++) {
        char buf[4];
        snprintf(buf, sizeof(buf), "%02X", param->notify.value[i]);
        hex += buf;
      }

      ESP_LOGD(TAG, "Notify: %d bytes: %s...", param->notify.value_len,
               hex.substr(0, 10).c_str());

      auto status = decode_status(hex);
      if (status.valid) {
        this->current_status_ = status;
        this->update_climate_state(status);
        this->last_update_ = millis();
      }
      break;
    }

    default:
      break;
  }

}

// ═══════════════════════════════════════════════════════════════════════════════
// Loop & State Update
// ═══════════════════════════════════════════════════════════════════════════════

void SabianaClimate::loop() {
  // Periodic poll via write command if no notification received recently
  if (this->char_handle_ != 0 && this->notifications_enabled_ &&
      !this->pending_control_) {
    uint32_t now = millis();
    if (now - this->last_update_ > this->update_interval_ms_ &&
        now - this->last_connect_attempt_ > 5000) {
      // Re-send init command to trigger a read/notification response
      ESP_LOGD(TAG, "Polling for status update...");
      this->send_init_command();
      this->last_connect_attempt_ = now;
    }
  }
}

void SabianaClimate::update_climate_state(const DeviceStatus &status) {
  // Map Mode → ESPHome ClimateMode
  ClimateMode ha_mode;
  if (!status.on) {
    ha_mode = ClimateMode::CLIMATE_MODE_OFF;
  } else {
    switch (status.mode) {
      case MODE_SUMMER:
        ha_mode = ClimateMode::CLIMATE_MODE_COOL;
        break;
      case MODE_WINTER:
        ha_mode = ClimateMode::CLIMATE_MODE_HEAT;
        break;
      case MODE_AUTO:
        ha_mode = ClimateMode::CLIMATE_MODE_HEAT_COOL;
        break;
      case MODE_FAN_ONLY:
      default:
        ha_mode = ClimateMode::CLIMATE_MODE_FAN_ONLY;
        break;
    }
  }
  this->mode = ha_mode;

  // Map Fan → ESPHome ClimateFanMode
  ClimateFanMode ha_fan;
  switch (status.fan) {
    case FAN_OFF:  ha_fan = ClimateFanMode::CLIMATE_FAN_OFF; break;
    case FAN_MIN:  ha_fan = ClimateFanMode::CLIMATE_FAN_LOW; break;
    case FAN_MED:  ha_fan = ClimateFanMode::CLIMATE_FAN_MEDIUM; break;
    case FAN_MAX:  ha_fan = ClimateFanMode::CLIMATE_FAN_HIGH; break;
    case FAN_AUTO:
    default:       ha_fan = ClimateFanMode::CLIMATE_FAN_AUTO; break;
  }
  this->fan_mode = ha_fan;

  // Map Presets
  if (status.night_mode) {
    this->preset = ClimatePreset::CLIMATE_PRESET_SLEEP;
  } else if (status.timer_on) {
    this->preset = ClimatePreset::CLIMATE_PRESET_ACTIVITY;
  } else {
    this->preset = ClimatePreset::CLIMATE_PRESET_NONE;
  }

  // Temperatures
  this->current_temperature = status.T1;
  this->target_temperature = status.set_point;

  // Update ranges based on current mode
  if (status.mode == MODE_WINTER) {
    this->traits.set_visual_min_temperature(status.range_low_winter);
    this->traits.set_visual_max_temperature(status.range_high_winter);
  } else if (status.mode == MODE_SUMMER) {
    this->traits.set_visual_min_temperature(status.range_low_summer);
    this->traits.set_visual_max_temperature(status.range_high_summer);
  } else {
    this->traits.set_visual_min_temperature(5.0f);
    this->traits.set_visual_max_temperature(35.0f);
  }

  this->publish_state();

  ESP_LOGD(TAG, "State: mode=%s fan=%s T=%.1f set=%.1f night=%d timer=%d",
           climate::climate_mode_to_string(ha_mode),
           climate::climate_fan_mode_to_string(ha_fan),
           status.T1, status.set_point,
           status.night_mode, status.timer_on);
}

}  // namespace sabiana
}  // namespace esphome

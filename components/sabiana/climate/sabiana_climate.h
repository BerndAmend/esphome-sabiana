#pragma once

#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/components/climate/climate.h"
#include "esphome/components/ble_client/ble_client.h"

#include <array>
#include <string>
#include <vector>

namespace esphome {
namespace sabiana {

// ── BLE Constants ───────────────────────────────────────────────────────────

constexpr const char *TAG = "sabiana";

// UUIDs from GatewayPlugin.java
inline const std::string SERVICE_UUID = "3350091a-ccc4-7799-994a-67623d4bffdc";
inline const std::string CHARACTERISTIC_UUID = "ed751d41-3a1b-f9a8-7342-c3e145e4b6bd";

// Advertising names from thdScanCallback.java
inline const std::vector<std::string> ADV_NAMES = {"SVET", "SVEV", "SVBT", "SVBA"};

// BLE write header: [0x06, payload_len, 0x00, ...payload]
constexpr uint8_t BLE_HEADER_BYTE0 = 0x06;
constexpr uint8_t BLE_HEADER_BYTE2 = 0x00;

// BLE read response: skip 6-byte prefix
constexpr int BLE_READ_PREFIX_LEN = 6;

// Init connect command (for cff/cvp/cfo/ntc/tmb units)
inline const std::vector<uint8_t> CMD_CONNECT = {0x01, 0x03, 0x08, 0x00, 0x00, 0x14};

// Main command prefix: 0x01 0x10 0x12 0x00 0x00 0x07 0x0E
inline const std::vector<uint8_t> CMD_PREFIX = {0x01, 0x10, 0x12, 0x00, 0x00, 0x07, 0x0E};

// Timer/night mode command prefix
inline const std::vector<uint8_t> CMD_TIMER_PREFIX = {0x01, 0x10, 0x09, 0x04, 0x00, 0x01, 0x02};

// Data word count for main command (10 words = 20 hex chars = 10 bytes)
constexpr int CMD_DATA_WORDS = 5;     // 5 words = 10 bytes

// Valid status response: starts with "50", min 80 hex chars
constexpr int STATUS_MIN_LEN = 80;
constexpr char STATUS_PREFIX = '5';
constexpr char STATUS_PREFIX2 = '0';

// ── Modes ────────────────────────────────────────────────────────────────────

enum Mode : uint8_t {
  MODE_SUMMER   = 0,  // Cooling
  MODE_WINTER   = 1,  // Heating
  MODE_AUTO     = 2,  // Automatic
  MODE_FAN_ONLY = 3,  // Fan only / ventilation
};

enum FanSpeed : uint8_t {
  FAN_OFF  = 0,
  FAN_MIN  = 1,
  FAN_MED  = 2,
  FAN_MAX  = 3,
  FAN_AUTO = 4,
};

// ── Decoded status ───────────────────────────────────────────────────────────

struct DeviceStatus {
  bool on{false};
  uint8_t mode{0};          // 0=Summer, 1=Winter, 2=Auto, 3=FanOnly
  uint8_t fan{0};
  float T1{0.0f};           // Ambient temperature °C
  float set_point{0.0f};    // Active setpoint °C
  float set_summer{0.0f};
  float set_winter{0.0f};
  float set_auto{0.0f};
  float range_low_summer{0.0f};
  float range_high_summer{0.0f};
  float range_low_winter{0.0f};
  float range_high_winter{0.0f};
  float range_auto{0.0f};
  bool night_mode{false};
  bool timer_on{false};
  bool resistance_on{false};
  bool auto_available{false};
  uint8_t flap_position{0};
  bool flap_present{false};
  std::string controller_model;
  std::string fw_version;
  std::string fw_version_est;
  std::array<bool, 16> alarms{};
  bool has_alarm{false};
  bool valid{false};
};

// ── Hex protocol utilities (port of the JS "G" class) ────────────────────────

// Position is 1-indexed (like the JS impl), each position = 4 hex chars = 2 bytes
// The hex string is uppercase, e.g. "502000270401..."

std::string get_raw(const std::string &hex, int pos);
std::string set_raw(const std::string &hex, int pos, const std::string &val);

int16_t get_int(const std::string &hex, int pos);
std::string set_int(const std::string &hex, int pos, int16_t val);

float get_double(const std::string &hex, int pos);
std::string set_double(const std::string &hex, int pos, float val);

uint8_t get_int_h(const std::string &hex, int pos);
uint8_t get_int_l(const std::string &hex, int pos);

// 16-bit bitfield: returns array of 16 booleans (LSB-first, byte-reversed order)
std::array<bool, 16> get_bit_to_bit_ok(const std::string &hex, int pos);
std::string set_bit_to_bit_ok(const std::array<bool, 16> &bits);

int16_t modulo(int16_t val);      // val >= 32768 ? val - 65536 : val
int16_t modulo_inverso(int16_t val);

// ── Encoder / Decoder ────────────────────────────────────────────────────────

std::string encode_command_data(bool on, uint8_t mode, uint8_t fan,
                           float set_point, uint8_t flap, bool flap_present,
                           bool night_mode, bool timer_on);

DeviceStatus decode_status(const std::string &hex);

// ── Climate Component ────────────────────────────────────────────────────────

class SabianaClimate : public climate::Climate, public ble_client::BLEClientNode {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;

  climate::ClimateTraits traits() override;
  void control(const climate::ClimateCall &call) override;

  // BLEClientNode: handle BLE events
  void gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                           esp_ble_gattc_cb_param_t *param) override;

  void set_update_interval(uint32_t interval_ms) { this->update_interval_ms_ = interval_ms; }

 protected:
  void write_command(const std::vector<uint8_t> &payload);
  void send_init_command();
  void update_climate_state(const DeviceStatus &status);
  void send_control_command();

  uint16_t service_handle_{0};
  uint16_t char_handle_{0};
  bool init_cmd_sent_{false};
  bool notifications_enabled_{false};
  uint32_t update_interval_ms_{30000};
  uint32_t last_update_{0};
  uint32_t last_connect_attempt_{0};

  // Cached state for command building
  DeviceStatus current_status_;
  bool pending_control_{false};
};

}  // namespace sabiana
}  // namespace esphome

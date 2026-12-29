#pragma once

#include <array>
#include <functional>
#include <vector>

#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/components/i2c/i2c.h"

#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif

namespace esphome::tkeyboard_s3_pro {

// I2C registers of the STM32G030 firmware (see LilyGO T-Keyboard-S3-Pro_Drive.h)
static constexpr uint8_t REG_LCD_CS = 0x01;
static constexpr uint8_t REG_KEY_TRIGGER = 0x02;
static constexpr uint8_t REG_LED_MODE = 0x03;
static constexpr uint8_t REG_LED_BRIGHTNESS = 0x04;
static constexpr uint8_t REG_LED_HUE_H = 0x05;
static constexpr uint8_t REG_LED_HUE_L = 0x06;
static constexpr uint8_t REG_LED_SATURATION = 0x07;
static constexpr uint8_t REG_LED_CONTROL_1 = 0x08;
static constexpr uint8_t REG_LED_CONTROL_2 = 0x09;
static constexpr uint8_t REG_FIRMWARE_VERSION = 0x10;

static constexpr uint8_t LED_CONTROL_CLEAR = 0x80;
static constexpr uint8_t LED_CONTROL_SHOW = 0x40;

static constexpr uint8_t MAX_PANELS = 5;
static constexpr uint8_t ALL_PANELS_MASK = 0x1F;

enum Device : uint8_t {
  DEVICE_HOST = 0,
  DEVICE_EXT = 1,
  DEVICE_COUNT = 2,
};

enum LedEffect : uint8_t {
  LED_EFFECT_OFF = 0,
  LED_EFFECT_SOLID = 1,
  LED_EFFECT_BLINK = 2,
  LED_EFFECT_FADE = 3,
  // The two LEDs of the key light up in turn
  LED_EFFECT_ALTERNATE = 4,
};

static constexpr uint8_t NUM_LEDS = 14;
/// Each key has two WS2812 LEDs: key 1 = LED 0+1, key 2 = 3+4, ... key 5 = 12+13 (STM32 firmware).
constexpr uint16_t key_led_mask(uint8_t key) { return 0b11 << ((key - 1) * 3); }

enum LedMode : uint8_t {
  LED_MODE_NORMAL = 0x01,
  LED_MODE_FREE = 0x02,
  LED_MODE_TEST_1 = 0x03,
  LED_MODE_TEST_2 = 0x04,
};

/// Bit for key / panel 1..5; the STM32 maps index 1 to bit 4 and index 5 to bit 0.
inline uint8_t index_to_bit(uint8_t index) { return 1 << (MAX_PANELS - index); }

using ConnectionCallback = std::function<void(Device device, bool connected)>;

class TKeyboardS3Pro : public Component, public i2c::I2CDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::HARDWARE; }

  void set_ext_address(uint8_t address) { this->ext_address_ = address; }
  void set_key_poll_interval(uint32_t ms) { this->key_poll_interval_ = ms; }
  void set_presence_interval(uint32_t ms) { this->presence_interval_ = ms; }
  void set_connect_delay(uint32_t ms) { this->connect_delay_ = ms; }
  void set_cs_delay(uint32_t ms) { this->cs_delay_ = ms; }
  void set_read_delay(uint32_t us) { this->read_delay_us_ = us; }
  void set_led_mode_on_connect(uint8_t mode) { this->led_mode_on_connect_ = mode; }
  void set_led_brightness_on_connect(uint8_t brightness) { this->led_brightness_on_connect_ = brightness; }

  bool is_connected(Device device) const { return this->devices_[device].connected; }
  uint8_t get_keys(Device device) const { return this->devices_[device].keys; }
  uint8_t get_firmware_version(Device device) const { return this->devices_[device].firmware_version; }

  bool write_register(Device device, uint8_t reg, uint8_t value);
  bool read_register(Device device, uint8_t reg, uint8_t *value);

  /// Set the raw LCD chip select mask of one module (bit 4 = panel 1 ... bit 0 = panel 5). Cached.
  bool set_lcd_cs(Device device, uint8_t mask);
  /// Select exactly the given panels of one module and deselect all panels of the other module.
  bool select_panels(Device device, uint8_t mask);
  /// Deselect all panels on all modules.
  void deselect_all();

  void set_led_mode(Device device, uint8_t mode);
  /// Free mode LED control: hue 0..360, saturation/brightness 0..100. Bit i of led_mask = LED i (0..13).
  /// With clear all other LEDs of the module are switched off.
  void set_leds(Device device, uint16_t led_mask, uint16_t hue, uint8_t saturation, uint8_t brightness,
                bool clear = true);

  /// Per-key LED with an effect, animated by the hub. Switches the module to free LED mode.
  /// period_ms: blink/fade cycle.
  void set_key_led(Device device, uint8_t key, LedEffect effect, uint16_t hue = 0, uint8_t saturation = 100,
                   uint8_t brightness = 50, uint16_t period_ms = 1000);
  void clear_key_leds(Device device);
  // Sends pending key LED changes now, e.g. before a blocking action delays the next loop
  void flush_key_leds() { this->update_key_leds_(); }
  void set_led_update_interval(uint32_t ms) { this->led_update_interval_ = ms; }

  /// Called before user automations, used by the display to re-initialise panels.
  void add_on_connection_internal_callback(ConnectionCallback &&callback) {
    this->internal_callbacks_.push_back(std::move(callback));
  }
  void add_on_connection_callback(ConnectionCallback &&callback) {
    this->connection_callbacks_.push_back(std::move(callback));
  }

#ifdef USE_BINARY_SENSOR
  void register_key_sensor(Device device, uint8_t index, binary_sensor::BinarySensor *sensor) {
    this->key_sensors_[device][index - 1] = sensor;
  }
  void register_connected_sensor(Device device, binary_sensor::BinarySensor *sensor) {
    this->connected_sensors_[device] = sensor;
  }
#endif

 protected:
  struct KeyLed {
    LedEffect effect{LED_EFFECT_OFF};
    uint16_t hue{0};
    uint8_t saturation{0};
    uint8_t brightness{0};
    uint16_t period{1000};
    // Last values sent; brightness 0xFF = unknown
    uint16_t sent_hue{0};
    uint8_t sent_saturation{0};
    uint8_t sent_brightness{0xFF};
    int8_t sent_phase{-1};  // ALTERNATE: LED of the pair that is on, -1 both
  };

  struct DeviceState {
    bool connected{false};
    bool cs_known{false};
    uint8_t cs_mask{0};
    uint8_t keys{0};
    // Keys read as pressed right after connecting are ignored until released (see poll_keys_)
    uint8_t keys_suppressed{0};
    uint32_t keys_settle_until{0};
    uint8_t keys_settle_polls{0};
    uint8_t failures{0};
    uint8_t firmware_version{0};
    uint32_t first_seen{0};
    bool key_leds_used{false};
    // Current HSV registers of the STM32, -1 = unknown
    int16_t reg_hue{-1};
    int16_t reg_saturation{-1};
    int16_t reg_brightness{-1};
    std::array<KeyLed, MAX_PANELS> key_leds{};
  };

  i2c::I2CDevice &dev_(Device device) { return device == DEVICE_HOST ? *this : this->ext_; }
  bool probe_(Device device);
  void poll_keys_();
  void check_presence_();
  void set_connected_(Device device, bool connected);
  void publish_keys_(Device device);
  void record_failure_(Device device);
  bool write_hsv_(Device device, uint16_t hue, uint8_t saturation, uint8_t brightness);
  bool write_led_mask_(Device device, uint16_t led_mask);
  void enter_key_led_mode_(Device device);
  void update_key_leds_();

  i2c::I2CDevice ext_;
  uint8_t ext_address_{0x02};
  std::array<DeviceState, DEVICE_COUNT> devices_{};

  uint32_t key_poll_interval_{20};
  uint32_t presence_interval_{500};
  uint32_t connect_delay_{300};
  uint32_t cs_delay_{10};
  uint32_t read_delay_us_{0};
  uint32_t last_key_poll_{0};
  uint32_t last_presence_check_{0};
  uint32_t led_update_interval_{50};
  uint32_t last_led_update_{0};
  int16_t led_mode_on_connect_{-1};
  int16_t led_brightness_on_connect_{-1};

  std::vector<ConnectionCallback> internal_callbacks_;
  std::vector<ConnectionCallback> connection_callbacks_;

#ifdef USE_BINARY_SENSOR
  std::array<std::array<binary_sensor::BinarySensor *, MAX_PANELS>, DEVICE_COUNT> key_sensors_{};
  std::array<binary_sensor::BinarySensor *, DEVICE_COUNT> connected_sensors_{};
#endif
};

class ConnectionTrigger : public Trigger<> {
 public:
  ConnectionTrigger(TKeyboardS3Pro *parent, Device device, bool connected) {
    parent->add_on_connection_callback([this, device, connected](Device dev, bool state) {
      if (dev == device && state == connected)
        this->trigger();
    });
  }
};

template<typename... Ts> class SetLedModeAction : public Action<Ts...>, public Parented<TKeyboardS3Pro> {
 public:
  TEMPLATABLE_VALUE(uint8_t, device)
  TEMPLATABLE_VALUE(uint8_t, mode)

  void play(const Ts &...x) override {
    this->parent_->set_led_mode(static_cast<Device>(this->device_.value(x...)), this->mode_.value(x...));
  }
};

template<typename... Ts> class SetLedsAction : public Action<Ts...>, public Parented<TKeyboardS3Pro> {
 public:
  TEMPLATABLE_VALUE(uint8_t, device)
  TEMPLATABLE_VALUE(uint16_t, leds)
  TEMPLATABLE_VALUE(uint16_t, hue)
  TEMPLATABLE_VALUE(uint8_t, saturation)
  TEMPLATABLE_VALUE(uint8_t, brightness)
  TEMPLATABLE_VALUE(bool, clear)

  void play(const Ts &...x) override {
    this->parent_->set_leds(static_cast<Device>(this->device_.value(x...)), this->leds_.value(x...),
                            this->hue_.value(x...), this->saturation_.value(x...), this->brightness_.value(x...),
                            this->clear_.value(x...));
  }
};

template<typename... Ts> class SetKeyLedAction : public Action<Ts...>, public Parented<TKeyboardS3Pro> {
 public:
  TEMPLATABLE_VALUE(uint8_t, device)
  TEMPLATABLE_VALUE(uint8_t, key)
  TEMPLATABLE_VALUE(uint8_t, effect)
  TEMPLATABLE_VALUE(uint16_t, hue)
  TEMPLATABLE_VALUE(uint8_t, saturation)
  TEMPLATABLE_VALUE(uint8_t, brightness)
  TEMPLATABLE_VALUE(uint16_t, period)

  void play(const Ts &...x) override {
    this->parent_->set_key_led(static_cast<Device>(this->device_.value(x...)), this->key_.value(x...),
                               static_cast<LedEffect>(this->effect_.value(x...)), this->hue_.value(x...),
                               this->saturation_.value(x...), this->brightness_.value(x...),
                               this->period_.value(x...));
  }
};

}  // namespace esphome::tkeyboard_s3_pro

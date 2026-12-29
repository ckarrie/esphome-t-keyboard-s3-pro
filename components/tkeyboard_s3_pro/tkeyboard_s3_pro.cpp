#include "tkeyboard_s3_pro.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::tkeyboard_s3_pro {

static const char *const TAG = "tkeyboard_s3_pro";
static constexpr uint8_t MAX_FAILURES = 3;
// Keys pressed within this time and this many key polls after a module connected are ignored until released.
// The polls matter as well, since drawing the new panels can block the loop for longer than the time.
static constexpr uint32_t KEY_SETTLE_MS = 500;
static constexpr uint8_t KEY_SETTLE_POLLS = 3;
// Hue written on firmware V1: 0x68 (low byte of 360) | 23 = 0x7F, with the high bit 0x17F = 383 = 23°
static constexpr uint16_t V1_HUE = 23;

static const char *device_name(Device device) { return device == DEVICE_HOST ? "host" : "ext"; }

void TKeyboardS3Pro::setup() {
  this->ext_.set_i2c_bus(this->bus_);
  this->ext_.set_i2c_address(this->ext_address_);

  for (uint8_t i = 0; i != DEVICE_COUNT; i++) {
    auto device = static_cast<Device>(i);
    if (this->probe_(device)) {
      // At boot the modules are already plugged in, no need to wait for the connector to settle
      this->set_connected_(device, true);
    } else {
#ifdef USE_BINARY_SENSOR
      if (this->connected_sensors_[device] != nullptr)
        this->connected_sensors_[device]->publish_initial_state(false);
#endif
    }
  }
  if (!this->is_connected(DEVICE_HOST)) {
    ESP_LOGE(TAG,
             "Host STM32 (0x%02X) not responding. If SWCLK (BOOT0) was bridged to 3.3V during power-on, the STM32 "
             "is in its bootloader: remove the bridge and power-cycle",
             this->address_);
    this->status_set_warning();
  }
}

void TKeyboardS3Pro::dump_config() {
  ESP_LOGCONFIG(TAG,
                "T-Keyboard-S3-Pro:\n"
                "  Host address: 0x%02X (%s, firmware 0x%02X)\n"
                "  Extension address: 0x%02X (%s, firmware 0x%02X)\n"
                "  Key poll interval: %" PRIu32 " ms\n"
                "  Presence interval: %" PRIu32 " ms\n"
                "  CS delay: %" PRIu32 " ms",
                this->address_, this->is_connected(DEVICE_HOST) ? "connected" : "missing",
                this->devices_[DEVICE_HOST].firmware_version, this->ext_address_,
                this->is_connected(DEVICE_EXT) ? "connected" : "missing",
                this->devices_[DEVICE_EXT].firmware_version, this->key_poll_interval_, this->presence_interval_,
                this->cs_delay_);
}

void TKeyboardS3Pro::loop() {
  const uint32_t now = millis();
  if (now - this->last_key_poll_ >= this->key_poll_interval_) {
    this->last_key_poll_ = now;
    this->poll_keys_();
  }
  if (now - this->last_led_update_ >= this->led_update_interval_) {
    this->last_led_update_ = now;
    this->update_key_leds_();
  }
  if (now - this->last_presence_check_ >= this->presence_interval_) {
    this->last_presence_check_ = now;
    this->check_presence_();
  }
}

bool TKeyboardS3Pro::write_register(Device device, uint8_t reg, uint8_t value) {
  const uint8_t data[2] = {reg, value};
  if (this->dev_(device).write(data, sizeof(data)) != i2c::ERROR_OK) {
    ESP_LOGV(TAG, "Write 0x%02X to %s failed", reg, device_name(device));
    this->record_failure_(device);
    return false;
  }
  return true;
}

bool TKeyboardS3Pro::read_register(Device device, uint8_t reg, uint8_t *value) {
  // The STM32 expects the register write to be terminated with STOP before the read (no repeated start)
  auto &dev = this->dev_(device);
  if (dev.write(&reg, 1) != i2c::ERROR_OK) {
    this->record_failure_(device);
    return false;
  }
  if (this->read_delay_us_ != 0)
    delayMicroseconds(this->read_delay_us_);
  if (dev.read(value, 1) != i2c::ERROR_OK) {
    this->record_failure_(device);
    return false;
  }
  return true;
}

bool TKeyboardS3Pro::probe_(Device device) {
  uint8_t version;
  if (this->dev_(device).write(nullptr, 0) != i2c::ERROR_OK)
    return false;
  if (this->read_register(device, REG_FIRMWARE_VERSION, &version))
    this->devices_[device].firmware_version = version;
  return true;
}

void TKeyboardS3Pro::record_failure_(Device device) {
  auto &state = this->devices_[device];
  state.cs_known = false;
  if (!state.connected)
    return;
  if (++state.failures >= MAX_FAILURES)
    this->set_connected_(device, false);
}

bool TKeyboardS3Pro::set_lcd_cs(Device device, uint8_t mask) {
  auto &state = this->devices_[device];
  if (!state.connected)
    return false;
  if (state.cs_known && state.cs_mask == mask)
    return true;
  if (!this->write_register(device, REG_LCD_CS, mask))
    return false;
  // A single acknowledged write can leave the previous panel selected.
  if (this->cs_delay_ != 0)
    delay(this->cs_delay_);
  if (!this->write_register(device, REG_LCD_CS, mask))
    return false;
  state.cs_known = true;
  state.cs_mask = mask;
  // The STM32 needs some time until the chip select lines have switched
  if (this->cs_delay_ != 0)
    delay(this->cs_delay_);
  return true;
}

bool TKeyboardS3Pro::select_panels(Device device, uint8_t mask) {
  auto other = device == DEVICE_HOST ? DEVICE_EXT : DEVICE_HOST;
  if (this->is_connected(other) && !this->set_lcd_cs(other, 0)) {
    ESP_LOGW(TAG, "Could not deselect %s panels", device_name(other));
    return false;
  }
  return this->set_lcd_cs(device, mask);
}

void TKeyboardS3Pro::deselect_all() {
  for (uint8_t i = 0; i != DEVICE_COUNT; i++) {
    if (this->is_connected(static_cast<Device>(i)))
      this->set_lcd_cs(static_cast<Device>(i), 0);
  }
}

void TKeyboardS3Pro::set_led_mode(Device device, uint8_t mode) {
  // Leaving free mode hands the LEDs back to the STM32, so the key LED effects stop
  if (mode != LED_MODE_FREE)
    this->devices_[device].key_leds_used = false;
  if (this->is_connected(device))
    this->write_register(device, REG_LED_MODE, mode);
}

bool TKeyboardS3Pro::write_hsv_(Device device, uint16_t hue, uint8_t saturation, uint8_t brightness) {
  auto &state = this->devices_[device];
  hue = std::min<uint16_t>(hue, 360);
  saturation = std::min<uint8_t>(saturation, 100);
  brightness = std::min<uint8_t>(brightness, 100);
  if (state.firmware_version == 0x01) {
    // Firmware V1 only ORs bits into the hue (power-on value 360), so any write ends up at 0x17F = 23° orange.
    // Write exactly that and keep the difference between warm and cool colours: warm = orange, cool = white.
    const bool warm = hue < 75 || hue >= 285;
    saturation = warm && saturation >= 40 ? 100 : 0;
    hue = V1_HUE;
  }
  // Only send registers that changed, the STM32 queues every command (max. 100)
  if (state.reg_hue != hue) {
    if (!this->write_register(device, REG_LED_HUE_H, hue >> 8) ||
        !this->write_register(device, REG_LED_HUE_L, hue & 0xFF))
      return false;
    state.reg_hue = hue;
  }
  if (state.reg_saturation != saturation) {
    if (!this->write_register(device, REG_LED_SATURATION, saturation))
      return false;
    state.reg_saturation = saturation;
  }
  if (state.reg_brightness != brightness) {
    if (!this->write_register(device, REG_LED_BRIGHTNESS, brightness))
      return false;
    state.reg_brightness = brightness;
  }
  return true;
}

bool TKeyboardS3Pro::write_led_mask_(Device device, uint16_t led_mask) {
  // LED_CONTROL_1: bit 5 = LED 0 ... bit 0 = LED 5; LED_CONTROL_2: bit 7 = LED 6 ... bit 0 = LED 13
  uint8_t control_1 = 0;
  uint8_t control_2 = 0;
  for (uint8_t led = 0; led != NUM_LEDS; led++) {
    if (!(led_mask & (1 << led)))
      continue;
    if (led < 6) {
      control_1 |= 1 << (5 - led);
    } else {
      control_2 |= 1 << (13 - led);
    }
  }
  if (control_1 != 0 && !this->write_register(device, REG_LED_CONTROL_1, control_1))
    return false;
  if (control_2 != 0 && !this->write_register(device, REG_LED_CONTROL_2, control_2))
    return false;
  return true;
}

void TKeyboardS3Pro::set_leds(Device device, uint16_t led_mask, uint16_t hue, uint8_t saturation,
                              uint8_t brightness, bool clear) {
  if (!this->is_connected(device))
    return;
  // Sequence of the LilyGO examples: set colour, (clear), select LEDs, show
  if (!this->write_hsv_(device, hue, saturation, brightness))
    return;
  if (clear && !this->write_register(device, REG_LED_CONTROL_1, LED_CONTROL_CLEAR))
    return;
  if (this->write_led_mask_(device, led_mask))
    this->write_register(device, REG_LED_CONTROL_1, LED_CONTROL_SHOW);
}

void TKeyboardS3Pro::enter_key_led_mode_(Device device) {
  auto &state = this->devices_[device];
  state.key_leds_used = true;
  for (auto &led : state.key_leds)
    led.sent_brightness = 0xFF;
  if (this->is_connected(device)) {
    this->write_register(device, REG_LED_MODE, LED_MODE_FREE);
    this->write_register(device, REG_LED_CONTROL_1, LED_CONTROL_CLEAR | LED_CONTROL_SHOW);
  }
}

void TKeyboardS3Pro::set_key_led(Device device, uint8_t key, LedEffect effect, uint16_t hue, uint8_t saturation,
                                 uint8_t brightness, uint16_t period_ms) {
  if (key < 1 || key > MAX_PANELS)
    return;
  auto &state = this->devices_[device];
  if (!state.key_leds_used)
    this->enter_key_led_mode_(device);
  auto &led = state.key_leds[key - 1];
  led.effect = effect;
  led.hue = hue;
  led.saturation = saturation;
  led.brightness = std::min<uint8_t>(brightness, 100);
  led.period = std::max<uint16_t>(period_ms, 2 * this->led_update_interval_);
}

void TKeyboardS3Pro::clear_key_leds(Device device) {
  for (uint8_t key = 1; key <= MAX_PANELS; key++)
    this->set_key_led(device, key, LED_EFFECT_OFF);
}

void TKeyboardS3Pro::update_key_leds_() {
  const uint32_t now = millis();
  for (uint8_t i = 0; i != DEVICE_COUNT; i++) {
    auto device = static_cast<Device>(i);
    auto &state = this->devices_[device];
    if (!state.connected || !state.key_leds_used)
      continue;
    bool changed = false;
    for (uint8_t key = 1; key <= MAX_PANELS; key++) {
      auto &led = state.key_leds[key - 1];
      uint8_t level = 0;
      int8_t phase = -1;
      switch (led.effect) {
        case LED_EFFECT_SOLID:
          level = led.brightness;
          break;
        case LED_EFFECT_BLINK:
          level = (now % led.period) < led.period / 2 ? led.brightness : 0;
          break;
        case LED_EFFECT_ALTERNATE:
          level = led.brightness;
          phase = (now % led.period) < led.period / 2 ? 0 : 1;
          break;
        case LED_EFFECT_FADE: {
          // Triangle wave in 10 steps, which keeps the number of I2C writes low
          const uint32_t phase = (now % led.period) * 20 / led.period;  // 0..19
          const uint32_t step = phase < 10 ? phase : 20 - phase;        // 0..10
          level = led.brightness * step / 10;
          break;
        }
        default:
          break;
      }
      const bool same_colour = led.sent_hue == led.hue && led.sent_saturation == led.saturation;
      if (led.sent_brightness == level && led.sent_phase == phase && (same_colour || level == 0))
        continue;
      if (phase < 0) {
        if (!this->write_hsv_(device, led.hue, led.saturation, level) ||
            !this->write_led_mask_(device, key_led_mask(key)))
          break;
      } else {
        // Both off, then the LED of this phase on
        const uint16_t lit = 1 << ((key - 1) * 3 + phase);
        if (!this->write_hsv_(device, led.hue, led.saturation, 0) ||
            !this->write_led_mask_(device, key_led_mask(key) & ~lit) ||
            !this->write_hsv_(device, led.hue, led.saturation, level) || !this->write_led_mask_(device, lit))
          break;
      }
      led.sent_phase = phase;
      led.sent_hue = led.hue;
      led.sent_saturation = led.saturation;
      led.sent_brightness = level;
      changed = true;
    }
    if (changed)
      this->write_register(device, REG_LED_CONTROL_1, LED_CONTROL_SHOW);
  }
}

void TKeyboardS3Pro::poll_keys_() {
  for (uint8_t i = 0; i != DEVICE_COUNT; i++) {
    auto device = static_cast<Device>(i);
    auto &state = this->devices_[device];
    if (!state.connected)
      continue;
    uint8_t keys;
    if (!this->read_register(device, REG_KEY_TRIGGER, &keys))
      continue;
    state.failures = 0;
    keys &= ALL_PANELS_MASK;
    // A freshly plugged in module can report keys as pressed before it has settled; that must not trigger
    // a key press. Such keys only count once they were released.
    if (state.keys_settle_until != 0) {
      if (state.keys_settle_polls != 0)
        state.keys_settle_polls--;
      if (state.keys_settle_polls != 0 || static_cast<int32_t>(millis() - state.keys_settle_until) < 0) {
        if (keys & ~state.keys_suppressed)
          ESP_LOGD(TAG, "%s: ignoring keys 0x%02X reported while settling", device_name(device), keys);
        state.keys_suppressed |= keys;
      } else
        state.keys_settle_until = 0;
    }
    state.keys_suppressed &= keys;
    keys &= ~state.keys_suppressed;
    if (keys != state.keys) {
      state.keys = keys;
      this->publish_keys_(device);
    }
  }
}

void TKeyboardS3Pro::check_presence_() {
  const uint32_t now = millis();
  for (uint8_t i = 0; i != DEVICE_COUNT; i++) {
    auto device = static_cast<Device>(i);
    auto &state = this->devices_[device];
    if (state.connected) {
      // Key polling detects a removal quickly; this covers a key_poll_interval longer than presence_interval
      if (this->dev_(device).write(nullptr, 0) != i2c::ERROR_OK)
        this->record_failure_(device);
      continue;
    }
    if (!this->probe_(device)) {
      state.first_seen = 0;
      continue;
    }
    // Debounce the connector: the module must answer for connect_delay before it is used
    if (state.first_seen == 0) {
      state.first_seen = now | 1;
      continue;
    }
    if (now - state.first_seen >= this->connect_delay_)
      this->set_connected_(device, true);
  }
}

void TKeyboardS3Pro::set_connected_(Device device, bool connected) {
  auto &state = this->devices_[device];
  state.connected = connected;
  state.failures = 0;
  state.first_seen = 0;
  state.cs_known = false;
  state.reg_hue = state.reg_saturation = state.reg_brightness = -1;
  ESP_LOGI(TAG, "%s module %s", device == DEVICE_HOST ? "Host" : "Extension", connected ? "connected" : "disconnected");

  if (connected) {
    // Unknown chip select state after power-up, start with all panels deselected
    this->set_lcd_cs(device, 0);
    state.keys = 0;
    state.keys_suppressed = 0;
    this->publish_keys_(device);
    if (this->led_brightness_on_connect_ >= 0)
      this->write_register(device, REG_LED_BRIGHTNESS, this->led_brightness_on_connect_);
    if (state.key_leds_used) {
      this->enter_key_led_mode_(device);
    } else if (this->led_mode_on_connect_ >= 0) {
      this->write_register(device, REG_LED_MODE, this->led_mode_on_connect_);
    }
    if (state.firmware_version == 0x01) {
      // LilyGO firmware V1 only ORs new bits into the hue and drops values above 104 (fixed in V2, issue #7)
      ESP_LOGW(TAG,
               "%s STM32 runs firmware V1: it cannot set the LED hue, warm colours are shown orange and cool "
               "colours white. Update the STM32 to V2 for real colours.",
               device_name(device));
    }
    if (device == DEVICE_HOST)
      this->status_clear_warning();
  } else {
    if (state.keys != 0) {
      state.keys = 0;
      this->publish_keys_(device);
    }
    if (device == DEVICE_HOST)
      this->status_set_warning();
  }

#ifdef USE_BINARY_SENSOR
  if (this->connected_sensors_[device] != nullptr)
    this->connected_sensors_[device]->publish_state(connected);
#endif
  for (auto &callback : this->internal_callbacks_)
    callback(device, connected);
  for (auto &callback : this->connection_callbacks_)
    callback(device, connected);
  // The settle time starts after the callbacks: initialising the panels blocks for longer than KEY_SETTLE_MS
  if (connected) {
    state.keys_settle_until = (millis() + KEY_SETTLE_MS) | 1;
    state.keys_settle_polls = KEY_SETTLE_POLLS;
  }
}

void TKeyboardS3Pro::publish_keys_(Device device) {
#ifdef USE_BINARY_SENSOR
  const uint8_t keys = this->devices_[device].keys;
  for (uint8_t index = 1; index <= MAX_PANELS; index++) {
    auto *sensor = this->key_sensors_[device][index - 1];
    if (sensor != nullptr)
      sensor->publish_state((keys & index_to_bit(index)) != 0);
  }
#endif
}

}  // namespace esphome::tkeyboard_s3_pro

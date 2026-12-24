#pragma once

#include "esphome/core/defines.h"

#ifdef USE_TKEYBOARD_HID

#include <deque>
#include <string>

#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/components/tinyusb_keyboard/keyboard.h"

namespace esphome::tkeyboard_s3_pro {

enum KeyboardLayout : uint8_t {
  LAYOUT_US = 0,
  LAYOUT_DE = 1,
};

struct KeyStroke {
  uint8_t key;
  uint8_t modifiers;
};

/// Types text on the connected PC through tinyusb_keyboard. Keystrokes are queued and sent one per
/// key_delay (press) + key_delay (release), since a press and release in the same loop would overwrite each other.
class HidTyper : public Component {
 public:
  void setup() override { this->disable_loop(); }
  void loop() override;
  void dump_config() override;

  void set_keyboard(tinyusb_keyboard::TinyUSBKeyboard *keyboard) { this->keyboard_ = keyboard; }
  void set_key_delay(uint32_t ms) { this->key_delay_ = ms; }
  void set_layout(KeyboardLayout layout) { this->layout_ = layout; }

  /// Queue UTF-8 text. Characters the layout cannot type are skipped.
  void type(const std::string &text, KeyboardLayout layout);
  void type(const std::string &text) { this->type(text, this->layout_); }
  void cancel();
  bool is_typing() const { return !this->queue_.empty() || this->pressed_; }

 protected:
  bool append_char_(uint32_t codepoint, KeyboardLayout layout);

  tinyusb_keyboard::TinyUSBKeyboard *keyboard_{nullptr};
  std::deque<KeyStroke> queue_;
  KeyboardLayout layout_{LAYOUT_US};
  uint32_t key_delay_{20};
  uint32_t last_change_{0};
  bool pressed_{false};
};

template<typename... Ts> class TypeTextAction : public Action<Ts...>, public Parented<HidTyper> {
 public:
  TEMPLATABLE_VALUE(std::string, text)

  void set_layout(KeyboardLayout layout) {
    this->layout_ = layout;
    this->has_layout_ = true;
  }
  void play(const Ts &...x) override {
    if (this->has_layout_) {
      this->parent_->type(this->text_.value(x...), this->layout_);
    } else {
      this->parent_->type(this->text_.value(x...));
    }
  }

 protected:
  KeyboardLayout layout_{LAYOUT_US};
  bool has_layout_{false};
};

template<typename... Ts> class TypeTextCancelAction : public Action<Ts...>, public Parented<HidTyper> {
 public:
  void play(const Ts &...x) override { this->parent_->cancel(); }
};

template<typename... Ts> class IsTypingCondition : public Condition<Ts...>, public Parented<HidTyper> {
 public:
  bool check(const Ts &...x) override { return this->parent_->is_typing(); }
};

}  // namespace esphome::tkeyboard_s3_pro

#endif  // USE_TKEYBOARD_HID

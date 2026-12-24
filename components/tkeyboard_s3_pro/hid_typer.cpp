#include "hid_typer.h"

#ifdef USE_TKEYBOARD_HID

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::tkeyboard_s3_pro {

static const char *const TAG = "tkeyboard_s3_pro.hid";

static constexpr uint8_t MOD_SHIFT = 0x02;
static constexpr uint8_t MOD_ALTGR = 0x40;  // right Alt

static constexpr uint8_t KEY_A = 0x04;
static constexpr uint8_t KEY_1 = 0x1E;
static constexpr uint8_t KEY_0 = 0x27;
static constexpr uint8_t KEY_ENTER = 0x28;
static constexpr uint8_t KEY_TAB = 0x2B;
static constexpr uint8_t KEY_SPACE = 0x2C;
static constexpr uint8_t KEY_NON_US_HASH = 0x32;
static constexpr uint8_t KEY_NON_US_BACKSLASH = 0x64;

// Keys of the US layout for the printable ASCII range that is not a letter or digit (position = usage id)
struct AsciiKey {
  char c;
  uint8_t key;
  uint8_t modifiers;
};

static const AsciiKey US_SYMBOLS[] = {
    {'!', 0x1E, MOD_SHIFT}, {'@', 0x1F, MOD_SHIFT}, {'#', 0x20, MOD_SHIFT}, {'$', 0x21, MOD_SHIFT},
    {'%', 0x22, MOD_SHIFT}, {'^', 0x23, MOD_SHIFT}, {'&', 0x24, MOD_SHIFT}, {'*', 0x25, MOD_SHIFT},
    {'(', 0x26, MOD_SHIFT}, {')', 0x27, MOD_SHIFT}, {'-', 0x2D, 0},         {'_', 0x2D, MOD_SHIFT},
    {'=', 0x2E, 0},         {'+', 0x2E, MOD_SHIFT}, {'[', 0x2F, 0},         {'{', 0x2F, MOD_SHIFT},
    {']', 0x30, 0},         {'}', 0x30, MOD_SHIFT}, {'\\', 0x31, 0},        {'|', 0x31, MOD_SHIFT},
    {';', 0x33, 0},         {':', 0x33, MOD_SHIFT}, {'\'', 0x34, 0},        {'"', 0x34, MOD_SHIFT},
    {'`', 0x35, 0},         {'~', 0x35, MOD_SHIFT}, {',', 0x36, 0},         {'<', 0x36, MOD_SHIFT},
    {'.', 0x37, 0},         {'>', 0x37, MOD_SHIFT}, {'/', 0x38, 0},         {'?', 0x38, MOD_SHIFT},
};

// German QWERTZ layout. '^' and '`' are dead keys and are followed by a space.
static const AsciiKey DE_SYMBOLS[] = {
    {'!', 0x1E, MOD_SHIFT},
    {'"', 0x1F, MOD_SHIFT},
    {'$', 0x21, MOD_SHIFT},
    {'%', 0x22, MOD_SHIFT},
    {'&', 0x23, MOD_SHIFT},
    {'/', 0x24, MOD_SHIFT},
    {'(', 0x25, MOD_SHIFT},
    {')', 0x26, MOD_SHIFT},
    {'=', 0x27, MOD_SHIFT},
    {'{', 0x24, MOD_ALTGR},
    {'[', 0x25, MOD_ALTGR},
    {']', 0x26, MOD_ALTGR},
    {'}', 0x27, MOD_ALTGR},
    {'?', 0x2D, MOD_SHIFT},
    {'\\', 0x2D, MOD_ALTGR},
    {'@', 0x14, MOD_ALTGR},
    {'+', 0x30, 0},
    {'*', 0x30, MOD_SHIFT},
    {'~', 0x30, MOD_ALTGR},
    {'#', KEY_NON_US_HASH, 0},
    {'\'', KEY_NON_US_HASH, MOD_SHIFT},
    {',', 0x36, 0},
    {';', 0x36, MOD_SHIFT},
    {'.', 0x37, 0},
    {':', 0x37, MOD_SHIFT},
    {'-', 0x38, 0},
    {'_', 0x38, MOD_SHIFT},
    {'<', KEY_NON_US_BACKSLASH, 0},
    {'>', KEY_NON_US_BACKSLASH, MOD_SHIFT},
    {'|', KEY_NON_US_BACKSLASH, MOD_ALTGR},
    {'^', 0x35, 0},
    {'`', 0x2E, MOD_SHIFT},
};

static int decode_utf8(const std::string &text, size_t &i) {
  const auto c = static_cast<uint8_t>(text[i++]);
  if (c < 0x80)
    return c;
  int extra = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
  if (extra < 0)
    return -1;
  uint32_t cp = c & (0x3F >> extra);
  while (extra-- > 0) {
    if (i >= text.size() || (static_cast<uint8_t>(text[i]) & 0xC0) != 0x80)
      return -1;
    cp = (cp << 6) | (static_cast<uint8_t>(text[i++]) & 0x3F);
  }
  return static_cast<int>(cp);
}

void HidTyper::dump_config() {
  ESP_LOGCONFIG(TAG,
                "HID text typer:\n"
                "  Key delay: %" PRIu32 " ms",
                this->key_delay_);
}

bool HidTyper::append_char_(uint32_t cp, KeyboardLayout layout) {
  const bool de = layout == LAYOUT_DE;
  if (cp >= 'a' && cp <= 'z') {
    uint8_t key = KEY_A + (cp - 'a');
    if (de && cp == 'y') {
      key = KEY_A + ('z' - 'a');
    } else if (de && cp == 'z') {
      key = KEY_A + ('y' - 'a');
    }
    this->queue_.push_back({key, 0});
    return true;
  }
  if (cp >= 'A' && cp <= 'Z') {
    if (!this->append_char_(cp - 'A' + 'a', layout))
      return false;
    this->queue_.back().modifiers = MOD_SHIFT;
    return true;
  }
  if (cp >= '1' && cp <= '9') {
    this->queue_.push_back({static_cast<uint8_t>(KEY_1 + (cp - '1')), 0});
    return true;
  }
  switch (cp) {
    case '0':
      this->queue_.push_back({KEY_0, 0});
      return true;
    case ' ':
      this->queue_.push_back({KEY_SPACE, 0});
      return true;
    case '\n':
      this->queue_.push_back({KEY_ENTER, 0});
      return true;
    case '\t':
      this->queue_.push_back({KEY_TAB, 0});
      return true;
    default:
      break;
  }
  if (de) {
    switch (cp) {
      case 0xE4:  // ä
        this->queue_.push_back({0x34, 0});
        return true;
      case 0xC4:  // Ä
        this->queue_.push_back({0x34, MOD_SHIFT});
        return true;
      case 0xF6:  // ö
        this->queue_.push_back({0x33, 0});
        return true;
      case 0xD6:  // Ö
        this->queue_.push_back({0x33, MOD_SHIFT});
        return true;
      case 0xFC:  // ü
        this->queue_.push_back({0x2F, 0});
        return true;
      case 0xDC:  // Ü
        this->queue_.push_back({0x2F, MOD_SHIFT});
        return true;
      case 0xDF:  // ß
        this->queue_.push_back({0x2D, 0});
        return true;
      case 0xA7:  // §
        this->queue_.push_back({0x20, MOD_SHIFT});
        return true;
      case 0xB0:  // °
        this->queue_.push_back({0x35, MOD_SHIFT});
        return true;
      case 0x20AC:  // €
        this->queue_.push_back({0x08, MOD_ALTGR});
        return true;
      default:
        break;
    }
  }
  const AsciiKey *begin = de ? DE_SYMBOLS : US_SYMBOLS;
  const AsciiKey *end = begin + (de ? sizeof(DE_SYMBOLS) / sizeof(AsciiKey) : sizeof(US_SYMBOLS) / sizeof(AsciiKey));
  for (const AsciiKey *entry = begin; entry != end; entry++) {
    if (static_cast<uint32_t>(static_cast<uint8_t>(entry->c)) == cp) {
      this->queue_.push_back({entry->key, entry->modifiers});
      // Dead keys on the German layout only produce the character when followed by a space
      if (de && (cp == '^' || cp == '`'))
        this->queue_.push_back({KEY_SPACE, 0});
      return true;
    }
  }
  return false;
}

void HidTyper::type(const std::string &text, KeyboardLayout layout) {
  size_t i = 0;
  while (i < text.size()) {
    const int cp = decode_utf8(text, i);
    if (cp < 0 || !this->append_char_(cp, layout)) {
      ESP_LOGW(TAG, "Cannot type character U+%04X with this layout, skipped", cp < 0 ? 0xFFFD : cp);
    }
  }
  if (!this->queue_.empty())
    this->enable_loop();
}

void HidTyper::cancel() {
  this->queue_.clear();
  if (this->pressed_) {
    this->keyboard_->release_keys();
    this->pressed_ = false;
  }
}

void HidTyper::loop() {
  const uint32_t now = millis();
  if (now - this->last_change_ < this->key_delay_)
    return;
  this->last_change_ = now;
  if (this->pressed_) {
    this->keyboard_->release_keys();
    this->pressed_ = false;
    return;
  }
  if (this->queue_.empty()) {
    this->disable_loop();
    return;
  }
  const KeyStroke stroke = this->queue_.front();
  this->queue_.pop_front();
  this->keyboard_->press_key(stroke.key, stroke.modifiers);
  this->pressed_ = true;
}

}  // namespace esphome::tkeyboard_s3_pro

#endif  // USE_TKEYBOARD_HID

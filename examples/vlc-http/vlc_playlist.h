// VLC playlist store for vlc-http.yaml.
// VLC's /requests/playlist.json can be several hundred kB for large playlists (e.g. IPTV channel lists),
// so the response is scanned in chunks and only the id and name of each entry are kept in PSRAM.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <esp_heap_caps.h>

#include "esphome/components/http_request/http_request.h"
#include "esphome/core/application.h"

namespace vlc_playlist {

class Playlist {
 public:
  static constexpr size_t MAX_NAME = 120;
  static constexpr uint8_t MAX_DEPTH = 32;

  size_t size() const { return this->count_; }
  /// Index of the entry VLC marks as current, or -1.
  int current() const { return this->current_; }
  uint32_t id(size_t index) const { return index < this->count_ ? this->entries_[index].id : 0; }
  const char *name(size_t index) const {
    return index < this->count_ ? this->names_ + this->entries_[index].name_offset : "";
  }

  /// Read the whole response body; returns false on a read error or invalid JSON nesting.
  bool load(esphome::http_request::HttpContainer *container) {
    this->clear();
    uint8_t chunk[1024];
    uint32_t last_data = esphome::millis();
    while (true) {
      const int read = container->read(chunk, sizeof(chunk));
      const auto result = esphome::http_request::http_read_loop_result(read, last_data, 5000,
                                                                      container->is_read_complete());
      if (result == esphome::http_request::HttpReadLoopResult::COMPLETE)
        break;
      if (result == esphome::http_request::HttpReadLoopResult::RETRY)
        continue;
      if (result != esphome::http_request::HttpReadLoopResult::DATA)
        return false;
      for (int i = 0; i < read; i++) {
        if (!this->feed_(static_cast<char>(chunk[i])))
          return false;
      }
      esphome::App.feed_wdt();
    }
    return this->depth_ == 0 && this->count_ > 0;
  }

  void clear() {
    this->count_ = 0;
    this->names_used_ = 0;
    this->current_ = -1;
    this->depth_ = 0;
    this->object_depth_ = -1;
    this->mode_ = Mode::VALUE;
    this->expect_key_ = false;
    this->key_ = Key::OTHER;
  }

 private:
  struct Entry {
    uint32_t id;
    uint32_t name_offset;
  };
  enum class Mode : uint8_t { VALUE, STRING, ESCAPE, UNICODE, LITERAL };
  enum class Key : uint8_t { OTHER, TYPE, NAME, ID, CURRENT };

  bool feed_(char c) {
    switch (this->mode_) {
      case Mode::STRING:
        if (c == '"') {
          this->mode_ = Mode::VALUE;
          this->token_[this->token_len_] = '\0';
          this->string_done_();
        } else if (c == '\\') {
          this->mode_ = Mode::ESCAPE;
        } else {
          this->append_(c);
        }
        return true;
      case Mode::ESCAPE:
        this->mode_ = Mode::STRING;
        switch (c) {
          case 'n':
          case 'r':
          case 't':
            this->append_(' ');
            break;
          case 'b':
          case 'f':
            break;
          case 'u':
            this->mode_ = Mode::UNICODE;
            this->unicode_ = 0;
            this->unicode_digits_ = 0;
            break;
          default:
            this->append_(c);
        }
        return true;
      case Mode::UNICODE: {
        const char *hex = "0123456789abcdef";
        const char *pos = strchr(hex, c | 0x20);
        if (pos == nullptr || c == '\0')
          return false;
        this->unicode_ = (this->unicode_ << 4) | (pos - hex);
        if (++this->unicode_digits_ == 4) {
          this->mode_ = Mode::STRING;
          this->append_codepoint_(this->unicode_);
        }
        return true;
      }
      case Mode::LITERAL:
        if (strchr(",}] \t\r\n", c) == nullptr) {
          this->append_(c);
          return true;
        }
        this->mode_ = Mode::VALUE;
        this->token_[this->token_len_] = '\0';
        this->value_done_();
        return this->structural_(c);
      case Mode::VALUE:
        return this->structural_(c);
    }
    return false;
  }

  bool structural_(char c) {
    switch (c) {
      case '{':
      case '[':
        if (this->depth_ >= MAX_DEPTH)
          return false;
        if (c == '{')
          this->object_mask_ |= 1u << this->depth_;
        else
          this->object_mask_ &= ~(1u << this->depth_);
        this->depth_++;
        this->expect_key_ = c == '{';
        if (c == '{') {
          // Fields are collected for the innermost object only; VLC playlist entries contain no nested objects.
          this->object_depth_ = this->depth_;
          this->type_leaf_ = false;
          this->has_id_ = false;
          this->is_current_ = false;
          this->name_[0] = '\0';
        }
        return true;
      case '}':
      case ']':
        if (this->depth_ == 0)
          return false;
        if (c == '}' && this->object_depth_ == this->depth_) {
          this->object_done_();
          this->object_depth_ = -1;
        }
        this->depth_--;
        this->expect_key_ = false;
        return true;
      case ',':
        this->expect_key_ = this->depth_ > 0 && (this->object_mask_ & (1u << (this->depth_ - 1)));
        return true;
      case ':':
        this->expect_key_ = false;
        return true;
      case '"':
        this->mode_ = Mode::STRING;
        this->token_len_ = 0;
        return true;
      case ' ':
      case '\t':
      case '\r':
      case '\n':
        return true;
      default:
        this->mode_ = Mode::LITERAL;
        this->token_len_ = 0;
        this->append_(c);
        return true;
    }
  }

  void string_done_() {
    if (this->expect_key_) {
      if (strcmp(this->token_, "type") == 0)
        this->key_ = Key::TYPE;
      else if (strcmp(this->token_, "name") == 0)
        this->key_ = Key::NAME;
      else if (strcmp(this->token_, "id") == 0)
        this->key_ = Key::ID;
      else if (strcmp(this->token_, "current") == 0)
        this->key_ = Key::CURRENT;
      else
        this->key_ = Key::OTHER;
      return;
    }
    this->value_done_();
  }

  void value_done_() {
    if (this->object_depth_ != this->depth_)
      return;
    switch (this->key_) {
      case Key::TYPE:
        this->type_leaf_ = strcmp(this->token_, "leaf") == 0;
        break;
      case Key::NAME: {
        // Drop a UTF-8 sequence that was cut off at MAX_NAME
        size_t len = this->token_len_;
        size_t lead = len;
        while (lead > 0 && (static_cast<uint8_t>(this->token_[lead - 1]) & 0xC0) == 0x80)
          lead--;
        if (lead > 0 && static_cast<uint8_t>(this->token_[lead - 1]) >= 0xC0) {
          const uint8_t first = this->token_[lead - 1];
          const size_t needed = first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : 2;
          if (len - (lead - 1) < needed)
            len = lead - 1;
        }
        memcpy(this->name_, this->token_, len);
        this->name_[len] = '\0';
        break;
      }
      case Key::ID:
        this->id_ = strtoul(this->token_, nullptr, 10);
        this->has_id_ = true;
        break;
      case Key::CURRENT:
        this->is_current_ = strcmp(this->token_, "current") == 0;
        break;
      case Key::OTHER:
        break;
    }
    this->key_ = Key::OTHER;
  }

  void object_done_() {
    if (!this->type_leaf_ || !this->has_id_)
      return;
    const size_t name_len = strlen(this->name_);
    if (!this->reserve_(name_len + 1))
      return;
    this->entries_[this->count_] = {this->id_, static_cast<uint32_t>(this->names_used_)};
    memcpy(this->names_ + this->names_used_, this->name_, name_len + 1);
    this->names_used_ += name_len + 1;
    if (this->is_current_)
      this->current_ = this->count_;
    this->count_++;
  }

  bool reserve_(size_t name_bytes) {
    if (this->count_ == this->entries_capacity_) {
      const size_t capacity = this->entries_capacity_ == 0 ? 256 : this->entries_capacity_ * 2;
      auto *entries = static_cast<Entry *>(
          heap_caps_realloc(this->entries_, capacity * sizeof(Entry), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (entries == nullptr)
        return false;
      this->entries_ = entries;
      this->entries_capacity_ = capacity;
    }
    if (this->names_used_ + name_bytes > this->names_capacity_) {
      size_t capacity = this->names_capacity_ == 0 ? 8192 : this->names_capacity_ * 2;
      while (capacity < this->names_used_ + name_bytes)
        capacity *= 2;
      auto *names = static_cast<char *>(heap_caps_realloc(this->names_, capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (names == nullptr)
        return false;
      this->names_ = names;
      this->names_capacity_ = capacity;
    }
    return true;
  }

  void append_(char c) {
    if (this->token_len_ < MAX_NAME)
      this->token_[this->token_len_++] = c;
  }

  void append_codepoint_(uint32_t cp) {
    // Surrogate halves are not combined; characters outside the BMP are not in the LVGL fonts anyway.
    if (cp >= 0xD800 && cp <= 0xDFFF)
      cp = '?';
    if (this->token_len_ + 3 > MAX_NAME)
      return;
    if (cp < 0x80) {
      this->token_[this->token_len_++] = static_cast<char>(cp);
    } else if (cp < 0x800) {
      this->token_[this->token_len_++] = static_cast<char>(0xC0 | (cp >> 6));
      this->token_[this->token_len_++] = static_cast<char>(0x80 | (cp & 0x3F));
    } else {
      this->token_[this->token_len_++] = static_cast<char>(0xE0 | (cp >> 12));
      this->token_[this->token_len_++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      this->token_[this->token_len_++] = static_cast<char>(0x80 | (cp & 0x3F));
    }
  }

  Entry *entries_{nullptr};
  size_t entries_capacity_{0};
  char *names_{nullptr};
  size_t names_capacity_{0};
  size_t names_used_{0};
  size_t count_{0};
  int current_{-1};

  Mode mode_{Mode::VALUE};
  Key key_{Key::OTHER};
  bool expect_key_{false};
  uint8_t depth_{0};
  int16_t object_depth_{-1};
  uint32_t object_mask_{0};
  char token_[MAX_NAME + 1]{};
  size_t token_len_{0};
  uint32_t unicode_{0};
  uint8_t unicode_digits_{0};

  bool type_leaf_{false};
  bool has_id_{false};
  bool is_current_{false};
  uint32_t id_{0};
  char name_[MAX_NAME + 1]{};
};

/// Shared store; YAML globals are declared before includes, so they cannot hold this type.
inline Playlist &playlist() {
  static Playlist instance;
  return instance;
}

}  // namespace vlc_playlist

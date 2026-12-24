#include "tkeyboard_display.h"

#include <algorithm>
#include <cstring>

#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome::tkeyboard_s3_pro {

static const char *const TAG = "tkeyboard_s3_pro.display";

static constexpr uint8_t CMD_SWRESET = 0x01;
static constexpr uint8_t CMD_INVOFF = 0x20;
static constexpr uint8_t CMD_INVON = 0x21;
static constexpr uint8_t CMD_CASET = 0x2A;
static constexpr uint8_t CMD_RASET = 0x2B;
static constexpr uint8_t CMD_RAMWR = 0x2C;
static constexpr uint8_t CMD_MADCTL = 0x36;

static constexpr uint8_t MADCTL_MY = 0x80;
static constexpr uint8_t MADCTL_MX = 0x40;
static constexpr uint8_t MADCTL_MV = 0x20;
static constexpr uint8_t MADCTL_BGR = 0x08;

static constexpr size_t CHUNK_SIZE = PANEL_SIZE * 2 * 16;

// Init sequences taken from Arduino_GFX 1.3.7 (Arduino_ST7735 / Arduino_GC9107), as used by the LilyGO examples.
// Format: command, length (| DELAY_FLAG), data bytes, [delay in ms].
static constexpr uint8_t DELAY_FLAG = 0x80;

static const uint8_t ST7735_INIT[] = {
    0x11, DELAY_FLAG, 120,  // SLPOUT
    0x3A, 1, 0x05,          // COLMOD: 16 bit
    0xE0, 16, 0x09, 0x16, 0x09, 0x20, 0x21, 0x1B, 0x13, 0x19, 0x17, 0x15, 0x1E, 0x2B, 0x04, 0x05, 0x02, 0x0E,
    0xE1, 16 | DELAY_FLAG, 0x0B, 0x14, 0x08, 0x1E, 0x22, 0x1D, 0x18, 0x1E, 0x1B, 0x1A, 0x24, 0x2B, 0x06, 0x06, 0x02,
    0x0F, 10,                 //
    0x13, DELAY_FLAG, 10,     // NORON
    0x29, 0,                  // DISPON
};

static const uint8_t GC9107_INIT[] = {
    0xEF, 0,                                                                                 //
    0xEB, 1, 0x14,                                                                           //
    0xFE, 0,                                                                                 //
    0xEF, 0,                                                                                 //
    0xEB, 1, 0x14,                                                                           //
    0x84, 1, 0x40,                                                                           //
    0x85, 1, 0xFF,                                                                           //
    0x86, 1, 0xFF,                                                                           //
    0x87, 1, 0xFF,                                                                           //
    0x88, 1, 0x0A,                                                                           //
    0x89, 1, 0x21,                                                                           //
    0x8A, 1, 0x00,                                                                           //
    0x8B, 1, 0x80,                                                                           //
    0x8C, 1, 0x01,                                                                           //
    0x8D, 1, 0x01,                                                                           //
    0x8E, 1, 0xFF,                                                                           //
    0x8F, 1, 0xFF,                                                                           //
    0xB6, 2, 0x00, 0x20,                                                                     //
    0x3A, 1, 0x05,                                                                           //
    0x90, 4, 0x08, 0x08, 0x08, 0x08,                                                         //
    0xBD, 1, 0x06,                                                                           //
    0xBC, 1, 0x00,                                                                           //
    0xFF, 3, 0x60, 0x01, 0x04,                                                               //
    0xC3, 1, 0x13,                                                                           //
    0xC4, 1, 0x13,                                                                           //
    0xC9, 1, 0x22,                                                                           //
    0xBE, 1, 0x11,                                                                           //
    0xE1, 2, 0x10, 0x0E,                                                                     //
    0xDF, 3, 0x21, 0x0C, 0x02,                                                               //
    0xF0, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,                                             //
    0xF1, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,                                             //
    0xF2, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,                                             //
    0xF3, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,                                             //
    0xED, 2, 0x1B, 0x0B,                                                                     //
    0xAE, 1, 0x77,                                                                           //
    0xCD, 1, 0x63,                                                                           //
    0x70, 9, 0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03,                           //
    0xE8, 1, 0x34,                                                                           //
    0x62, 12, 0x18, 0x0D, 0x71, 0xED, 0x70, 0x70, 0x18, 0x0F, 0x71, 0xEF, 0x70, 0x70,        //
    0x63, 12, 0x18, 0x11, 0x71, 0xF1, 0x70, 0x70, 0x18, 0x13, 0x71, 0xF3, 0x70, 0x70,        //
    0x64, 7, 0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07,                                       //
    0x66, 10, 0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00,                    //
    0x67, 10, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98,                    //
    0x74, 7, 0x10, 0x85, 0x80, 0x00, 0x00, 0x4E, 0x00,                                       //
    0x98, 2, 0x3E, 0x07,                                                                     //
    0x35, 0,                                                                                 //
    0x11, DELAY_FLAG, 120,                                                                   // SLPOUT
    0x29, DELAY_FLAG, 20,                                                                    // DISPON
};

// Column/row offsets as in pin_config.h: {col_offset_1, row_offset_1, col_offset_2, row_offset_2}
static const uint8_t MODEL_OFFSETS[2][4] = {
    {2, 3, 2, 3},  // ST7735
    {2, 1, 0, 0},  // GC9107
};

static const char *model_name(PanelModel model) { return model == MODEL_GC9107 ? "GC9107" : "ST7735"; }

void TKeyboardDisplay::setup() {
  this->spi_setup();
  this->dc_pin_->setup();
  this->dc_pin_->digital_write(false);

  RAMAllocator<uint8_t> allocator(RAMAllocator<uint8_t>::ALLOC_INTERNAL);
  this->chunk_ = allocator.allocate(CHUNK_SIZE);
  if (this->chunk_ == nullptr) {
    ESP_LOGE(TAG, "Could not allocate transfer buffer");
    this->mark_failed();
    return;
  }

  if (this->reset_pin_ != nullptr) {
    // The reset line is shared by all panels of the host and the slave
    this->reset_pin_->setup();
    this->reset_pin_->digital_write(true);
    delay(10);
    this->reset_pin_->digital_write(false);
    delay(20);
    this->reset_pin_->digital_write(true);
    delay(120);
  }

  // Panels only accept commands while selected; initialise every panel of all connected modules at once
  auto *hub = this->hub_;
  for (uint8_t i = 0; i != DEVICE_COUNT; i++) {
    auto device = static_cast<Device>(i);
    if (hub->is_connected(device))
      hub->set_lcd_cs(device, ALL_PANELS_MASK);
  }
  if (this->reset_pin_ == nullptr) {
    this->command_(CMD_SWRESET);
    delay(150);
  }
  this->send_init_sequence_();
  this->apply_rotation_();
  this->enable();
  this->set_window_(0, 0, PANEL_SIZE - 1, PANEL_SIZE - 1);
  this->push_color_(0, PANEL_SIZE * PANEL_SIZE);
  this->disable();
  hub->deselect_all();

  hub->add_on_connection_internal_callback([this](Device device, bool connected) {
    if (connected && !this->is_failed())
      this->init_device_(device, true);
  });
}

void TKeyboardDisplay::dump_config() {
  LOG_DISPLAY("", "T-Keyboard-S3-Pro Display", this);
  ESP_LOGCONFIG(TAG,
                "  Model: %s\n"
                "  Canvas: %dx%d\n"
                "  Panel rotation: %d\n"
                "  Invert colors: %s\n"
                "  Panels: %u",
                model_name(this->model_), this->width_, this->height_, this->rotation_index_ * 90,
                YESNO(this->invert_colors_), static_cast<unsigned>(this->panels_.size()));
  for (const auto &panel : this->panels_) {
    ESP_LOGCONFIG(TAG, "    %s %u at %d,%d", panel.device == DEVICE_HOST ? "host " : "slave", panel.index, panel.x,
                  panel.y);
  }
  LOG_PIN("  DC Pin: ", this->dc_pin_);
  LOG_PIN("  Reset Pin: ", this->reset_pin_);
}

void TKeyboardDisplay::update() { this->do_update_(); }

void TKeyboardDisplay::init_device_(Device device, bool software_reset) {
  ESP_LOGD(TAG, "Initialising panels of the %s module", device == DEVICE_HOST ? "host" : "slave");
  if (!this->hub_->select_panels(device, ALL_PANELS_MASK))
    return;
  if (software_reset) {
    this->command_(CMD_SWRESET);
    delay(150);
  }
  this->send_init_sequence_();
  this->apply_rotation_();
  this->enable();
  this->set_window_(0, 0, PANEL_SIZE - 1, PANEL_SIZE - 1);
  this->push_color_(0, PANEL_SIZE * PANEL_SIZE);
  this->disable();
  this->hub_->set_lcd_cs(device, 0);
}

void TKeyboardDisplay::send_init_sequence_() {
  const uint8_t *seq = this->model_ == MODEL_GC9107 ? GC9107_INIT : ST7735_INIT;
  const size_t len = this->model_ == MODEL_GC9107 ? sizeof(GC9107_INIT) : sizeof(ST7735_INIT);
  size_t i = 0;
  while (i + 1 < len) {
    const uint8_t cmd = seq[i++];
    const uint8_t flags = seq[i++];
    const uint8_t count = flags & ~DELAY_FLAG;
    this->command_(cmd, seq + i, count);
    i += count;
    if (flags & DELAY_FLAG)
      delay(seq[i++]);
  }
  this->command_(this->invert_colors_ ? CMD_INVON : CMD_INVOFF);
}

void TKeyboardDisplay::apply_rotation_() {
  static const uint8_t MADCTL[4] = {MADCTL_MX | MADCTL_MY, MADCTL_MY | MADCTL_MV, 0, MADCTL_MX | MADCTL_MV};
  uint8_t madctl = MADCTL[this->rotation_index_];
  if (this->bgr_)
    madctl |= MADCTL_BGR;
  this->command_(CMD_MADCTL, &madctl, 1);
}

void TKeyboardDisplay::set_panel_rotation(int degrees) {
  this->rotation_index_ = (((degrees / 90) % 4) + 4) % 4;
  if (this->is_failed() || this->chunk_ == nullptr)
    return;
  auto *hub = this->hub_;
  for (uint8_t i = 0; i != DEVICE_COUNT; i++) {
    auto device = static_cast<Device>(i);
    if (hub->is_connected(device))
      hub->set_lcd_cs(device, ALL_PANELS_MASK);
  }
  this->apply_rotation_();
  hub->deselect_all();
}

void TKeyboardDisplay::set_panel_position(Device device, uint8_t index, int x, int y) {
  for (auto &panel : this->panels_) {
    if (panel.device == device && panel.index == index) {
      panel.x = x;
      panel.y = y;
    }
  }
}

void TKeyboardDisplay::set_panel_visible(Device device, uint8_t index, bool visible) {
  if (index < 1 || index > MAX_PANELS)
    return;
  if (visible) {
    this->hidden_[device] &= ~index_to_bit(index);
  } else {
    this->hidden_[device] |= index_to_bit(index);
  }
}

void TKeyboardDisplay::command_(uint8_t cmd, const uint8_t *data, size_t len) {
  this->enable();
  this->dc_pin_->digital_write(false);
  this->write_byte(cmd);
  this->dc_pin_->digital_write(true);
  if (len != 0)
    this->write_array(data, len);
  this->disable();
}

// Must be called inside enable()/disable(); leaves the panel ready to receive pixel data.
void TKeyboardDisplay::set_window_(int x0, int y0, int x1, int y1) {
  const uint8_t *offsets = MODEL_OFFSETS[this->model_];
  uint8_t x_start, y_start;
  switch (this->rotation_index_) {
    case 1:
      x_start = offsets[1];
      y_start = offsets[2];
      break;
    case 2:
      x_start = offsets[2];
      y_start = offsets[3];
      break;
    case 3:
      x_start = offsets[3];
      y_start = offsets[0];
      break;
    default:
      x_start = offsets[0];
      y_start = offsets[1];
      break;
  }
  x0 += x_start;
  x1 += x_start;
  y0 += y_start;
  y1 += y_start;
  const uint8_t caset[4] = {static_cast<uint8_t>(x0 >> 8), static_cast<uint8_t>(x0), static_cast<uint8_t>(x1 >> 8),
                            static_cast<uint8_t>(x1)};
  const uint8_t raset[4] = {static_cast<uint8_t>(y0 >> 8), static_cast<uint8_t>(y0), static_cast<uint8_t>(y1 >> 8),
                            static_cast<uint8_t>(y1)};
  this->dc_pin_->digital_write(false);
  this->write_byte(CMD_CASET);
  this->dc_pin_->digital_write(true);
  this->write_array(caset, sizeof(caset));
  this->dc_pin_->digital_write(false);
  this->write_byte(CMD_RASET);
  this->dc_pin_->digital_write(true);
  this->write_array(raset, sizeof(raset));
  this->dc_pin_->digital_write(false);
  this->write_byte(CMD_RAMWR);
  this->dc_pin_->digital_write(true);
}

void TKeyboardDisplay::flush_chunk_() {
  if (this->chunk_len_ != 0) {
    this->write_array(this->chunk_, this->chunk_len_);
    this->chunk_len_ = 0;
  }
}

void TKeyboardDisplay::push_color_(uint16_t color, size_t count) {
  const uint8_t hi = color >> 8;
  const uint8_t lo = color & 0xFF;
  const size_t fill_pixels = std::min(count, CHUNK_SIZE / 2);
  for (size_t i = 0; i != fill_pixels; i++) {
    this->chunk_[i * 2] = hi;
    this->chunk_[i * 2 + 1] = lo;
  }
  while (count != 0) {
    const size_t n = std::min(count, fill_pixels);
    this->write_array(this->chunk_, n * 2);
    count -= n;
  }
}

bool TKeyboardDisplay::select_panel_(const Panel &panel) {
  return this->hub_->select_panels(panel.device, index_to_bit(panel.index));
}

const Panel *TKeyboardDisplay::find_panel_(int x, int y) const {
  for (const auto &panel : this->panels_) {
    if (x >= panel.x && x < panel.x + PANEL_SIZE && y >= panel.y && y < panel.y + PANEL_SIZE)
      return &panel;
  }
  return nullptr;
}

void TKeyboardDisplay::draw_pixel_at(int x, int y, Color color) {
  if (this->is_failed() || !this->get_clipping().inside(x, y))
    return;
  const Panel *panel = this->find_panel_(x, y);
  if (panel == nullptr || (this->hidden_[panel->device] & index_to_bit(panel->index)) ||
      !this->hub_->is_connected(panel->device) || !this->select_panel_(*panel))
    return;
  const uint16_t c = display::ColorUtil::color_to_565(color);
  const uint8_t data[2] = {static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c)};
  this->enable();
  this->set_window_(x - panel->x, y - panel->y, x - panel->x, y - panel->y);
  this->write_array(data, sizeof(data));
  this->disable();
}

void TKeyboardDisplay::fill(Color color) {
  if (this->is_failed())
    return;
  if (this->is_clipping()) {
    display::Display::fill(color);
    return;
  }
  const uint16_t c = display::ColorUtil::color_to_565(color);
  // All selected panels of one module receive the same data, so every module is filled in a single transfer
  for (uint8_t i = 0; i != DEVICE_COUNT; i++) {
    auto device = static_cast<Device>(i);
    if (!this->hub_->is_connected(device))
      continue;
    uint8_t mask = 0;
    for (const auto &panel : this->panels_) {
      if (panel.device == device)
        mask |= index_to_bit(panel.index);
    }
    mask &= ~this->hidden_[device];
    if (mask == 0 || !this->hub_->select_panels(device, mask))
      continue;
    this->enable();
    this->set_window_(0, 0, PANEL_SIZE - 1, PANEL_SIZE - 1);
    this->push_color_(c, PANEL_SIZE * PANEL_SIZE);
    this->disable();
  }
}

void TKeyboardDisplay::draw_pixels_internal(int x_start, int y_start, int w, int h, const uint8_t *ptr,
                                            display::ColorBitness bitness, bool big_endian, int x_offset,
                                            int y_offset, int x_pad) {
  if (this->is_failed() || w <= 0 || h <= 0)
    return;
  if (bitness != display::COLOR_BITNESS_565 || this->is_clipping()) {
    display::Display::draw_pixels_internal(x_start, y_start, w, h, ptr, bitness, big_endian, x_offset, y_offset,
                                           x_pad);
    return;
  }
  const size_t stride = x_offset + w + x_pad;
  for (const auto &panel : this->panels_) {
    const int x0 = std::max(x_start, static_cast<int>(panel.x));
    const int x1 = std::min(x_start + w, panel.x + PANEL_SIZE);
    const int y0 = std::max(y_start, static_cast<int>(panel.y));
    const int y1 = std::min(y_start + h, panel.y + PANEL_SIZE);
    if (x0 >= x1 || y0 >= y1)
      continue;
    if ((this->hidden_[panel.device] & index_to_bit(panel.index)) || !this->hub_->is_connected(panel.device))
      continue;
    if (!this->select_panel_(panel))
      continue;

    this->enable();
    this->set_window_(x0 - panel.x, y0 - panel.y, x1 - panel.x - 1, y1 - panel.y - 1);
    const size_t row_bytes = (x1 - x0) * 2;
    for (int y = y0; y != y1; y++) {
      const uint8_t *src = ptr + ((y_offset + y - y_start) * stride + x_offset + x0 - x_start) * 2;
      if (this->chunk_len_ + row_bytes > CHUNK_SIZE)
        this->flush_chunk_();
      uint8_t *dst = this->chunk_ + this->chunk_len_;
      if (big_endian) {
        memcpy(dst, src, row_bytes);
      } else {
        for (size_t i = 0; i < row_bytes; i += 2) {
          dst[i] = src[i + 1];
          dst[i + 1] = src[i];
        }
      }
      this->chunk_len_ += row_bytes;
    }
    this->flush_chunk_();
    this->disable();
  }
}

}  // namespace esphome::tkeyboard_s3_pro

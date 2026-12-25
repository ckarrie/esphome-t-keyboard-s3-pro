#pragma once

#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/components/display/display.h"
#include "esphome/components/spi/spi.h"
#include "tkeyboard_s3_pro.h"

namespace esphome::tkeyboard_s3_pro {

static constexpr int PANEL_SIZE = 128;

enum PanelModel : uint8_t {
  MODEL_ST7735 = 0,
  MODEL_GC9107 = 1,
};

struct Panel {
  Device device;
  uint8_t index;  // 1..5
  int16_t x;
  int16_t y;
};

/// One virtual canvas spanning all 128x128 panels of host and extension. LVGL (or a lambda) draws onto the canvas,
/// the driver routes every block to the panels it overlaps, switching the panel chip select via the STM32.
class TKeyboardDisplay : public display::Display,
                         public spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST, spi::CLOCK_POLARITY_LOW,
                                               spi::CLOCK_PHASE_LEADING, spi::DATA_RATE_10MHZ> {
 public:
  void setup() override;
  void dump_config() override;
  void update() override;
  float get_setup_priority() const override { return setup_priority::HARDWARE - 1.0f; }

  display::DisplayType get_display_type() override { return display::DISPLAY_TYPE_COLOR; }
  void draw_pixel_at(int x, int y, Color color) override;
  void fill(Color color) override;

  void set_hub(TKeyboardS3Pro *hub) { this->hub_ = hub; }
  void set_dc_pin(GPIOPin *pin) { this->dc_pin_ = pin; }
  void set_reset_pin(GPIOPin *pin) { this->reset_pin_ = pin; }
  void set_model(PanelModel model) { this->model_ = model; }
  void set_dimensions(int width, int height) {
    this->width_ = width;
    this->height_ = height;
  }
  void set_invert_colors(bool invert) { this->invert_colors_ = invert; }
  void set_bgr(bool bgr) { this->bgr_ = bgr; }
  void add_panel(Device device, uint8_t index, int x, int y) {
    this->panels_.push_back({device, index, static_cast<int16_t>(x), static_cast<int16_t>(y)});
  }

  /// Move a panel on the canvas at runtime (e.g. to switch between layouts). Call lvgl.widget.redraw afterwards.
  void set_panel_position(Device device, uint8_t index, int x, int y);
  /// Hide/show a panel at runtime; hidden panels are not updated.
  void set_panel_visible(Device device, uint8_t index, bool visible);
  /// Rotate the image of every panel (0, 90, 180, 270), e.g. when the keyboard is mounted rotated.
  void set_panel_rotation(int degrees);

 protected:
  int get_width_internal() override { return this->width_; }
  int get_height_internal() override { return this->height_; }
  void draw_pixels_internal(int x_start, int y_start, int w, int h, const uint8_t *ptr, display::ColorBitness bitness,
                            bool big_endian, int x_offset, int y_offset, int x_pad) override;

  void init_device_(Device device, bool software_reset);
  void send_init_sequence_();
  void apply_rotation_();
  void command_(uint8_t cmd, const uint8_t *data = nullptr, size_t len = 0);
  void set_window_(int x0, int y0, int x1, int y1);
  void flush_chunk_();
  void push_color_(uint16_t color, size_t count);
  bool select_panel_(const Panel &panel);
  const Panel *find_panel_(int x, int y) const;
  uint8_t connected_mask_(Device device) const;

  TKeyboardS3Pro *hub_{nullptr};
  GPIOPin *dc_pin_{nullptr};
  GPIOPin *reset_pin_{nullptr};
  PanelModel model_{MODEL_ST7735};
  int width_{0};
  int height_{0};
  bool invert_colors_{true};
  bool bgr_{true};
  uint8_t rotation_index_{0};
  std::vector<Panel> panels_;
  std::array<uint8_t, DEVICE_COUNT> hidden_{};

  uint8_t *chunk_{nullptr};
  size_t chunk_len_{0};
};

}  // namespace esphome::tkeyboard_s3_pro

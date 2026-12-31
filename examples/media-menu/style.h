// Style setters that skip unchanged values.
// LVGL redraws an object on every style change, even to the value it already has. The render scripts run
// periodically, and every redraw of a key display blocks the main loop (chip select switch via the STM32 plus the
// SPI transfer), which made scrolling text stutter and delayed key presses.
#pragma once

#include <lvgl.h>

namespace style {

#define STYLE_SETTER(name, type, same)                                                         \
  inline void name(lv_obj_t *obj, type value, lv_style_selector_t selector) {                \
    const auto current = lv_obj_get_style_##name(obj, lv_obj_style_get_selector_part(selector)); \
    if (!(same))                                                                             \
      lv_obj_set_style_##name(obj, value, selector);                                         \
  }

STYLE_SETTER(text_color, lv_color_t, lv_color_eq(current, value))
STYLE_SETTER(bg_color, lv_color_t, lv_color_eq(current, value))
STYLE_SETTER(bg_grad_color, lv_color_t, lv_color_eq(current, value))
STYLE_SETTER(arc_color, lv_color_t, lv_color_eq(current, value))
STYLE_SETTER(line_color, lv_color_t, lv_color_eq(current, value))
STYLE_SETTER(border_color, lv_color_t, lv_color_eq(current, value))
STYLE_SETTER(image_recolor, lv_color_t, lv_color_eq(current, value))
STYLE_SETTER(text_opa, lv_opa_t, current == value)
STYLE_SETTER(bg_opa, lv_opa_t, current == value)
STYLE_SETTER(arc_opa, lv_opa_t, current == value)
STYLE_SETTER(border_opa, lv_opa_t, current == value)
STYLE_SETTER(opa, lv_opa_t, current == value)
STYLE_SETTER(image_recolor_opa, lv_opa_t, current == value)
STYLE_SETTER(image_opa, lv_opa_t, current == value)

#undef STYLE_SETTER

// lv_arc_set_angles always invalidates the knob area, even for the same angles
inline void arc_angles(lv_obj_t *arc, lv_value_precise_t start, lv_value_precise_t end) {
  if (lv_arc_get_angle_start(arc) != start || lv_arc_get_angle_end(arc) != end)
    lv_arc_set_angles(arc, start, end);
}

}  // namespace style

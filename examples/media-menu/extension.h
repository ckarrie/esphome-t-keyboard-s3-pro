// Extension module (E1–E5) for media-menu.yaml: the content of its five displays per view.
// The YAML script ext_render describes each display as a Tile; apply() only touches LVGL when a tile changed,
// so the script can run often without redrawing the panels.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

#include <lvgl.h>

#include "style.h"

namespace extension {

enum Kind : uint8_t {
  KIND_EMPTY,
  KIND_ICON,   // icon with caption, like the host keys
  KIND_INFO,   // small coloured header with a wrapped text (now playing)
  KIND_VALUE,  // drawn value of a game; colours fill the display
  KIND_TIME,   // large time (clock, timer) with a small note and optionally a title below
  KIND_EPG,    // TV channel: name as header, current programme, the next one in small
};

struct Tile {
  Kind kind = KIND_EMPTY;
  const char *icon = "";
  uint32_t color = 0xFFFFFF;  // icon, header or value colour
  std::string text;           // caption, info text or value
  std::string header;         // info and value tiles
  uint32_t fill = 0;          // value tiles: background colour, 0 = none
  std::string note;           // appointment and time tiles: small line ("in 3 T", "läuft")
  std::string title;          // time tiles: appointment title below the note
  uint32_t time_color = 0xFFFFFF;

  bool operator==(const Tile &other) const {
    return kind == other.kind && std::string(icon) == other.icon && color == other.color && text == other.text &&
           header == other.header && fill == other.fill && note == other.note && title == other.title &&
           time_color == other.time_color;
  }
};

inline Tile icon(const char *icon, uint32_t color, const std::string &caption) {
  Tile tile;
  tile.kind = KIND_ICON;
  tile.icon = icon;
  tile.color = color;
  tile.text = caption;
  return tile;
}

inline Tile info(const std::string &header, uint32_t color, const std::string &text) {
  Tile tile;
  tile.kind = KIND_INFO;
  tile.header = header;
  tile.color = color;
  tile.text = text;
  return tile;
}

// Info tile for an appointment: small note (relative day) and the title in several smaller lines
inline Tile appointment(const std::string &header, uint32_t color, const std::string &note, const std::string &text) {
  Tile tile = info(header, color, text);
  tile.note = note;
  return tile;
}

// Large time: a timer (header, time, state) or the clock (time, relative day, appointment title)
inline Tile time(const std::string &header, uint32_t color, const std::string &value, uint32_t value_color,
                 const std::string &note, const std::string &title = "") {
  Tile tile;
  tile.kind = KIND_TIME;
  tile.header = header;
  tile.color = color;
  tile.text = value;
  tile.time_color = value_color;
  tile.note = note;
  tile.title = title;
  return tile;
}

// TV channel with its programme; the progress runs along the edge
inline Tile epg(const std::string &header, uint32_t color, const std::string &now, const std::string &next) {
  Tile tile;
  tile.kind = KIND_EPG;
  tile.header = header;
  tile.color = color;
  tile.text = now;
  tile.note = next;
  return tile;
}

// The labels of one extension display (see the top_layer in media-menu.yaml)
struct Widgets {
  lv_obj_t *tile;
  lv_obj_t *icon;     // mdi_64
  lv_obj_t *caption;  // text_22 at the bottom
  lv_obj_t *header;   // text_14 at the top
  lv_obj_t *body;     // text_22, wrapped, below the header
  lv_obj_t *large;    // draw_80: letters, one and two digits
  lv_obj_t *small;    // draw_56: three digits
  lv_obj_t *note;     // text_12 below the header (appointments)
  lv_obj_t *text;     // text_18, wrapped below the note (appointments)
  lv_obj_t *time;     // time_36 (clock, timer)
};

inline void set_text(lv_obj_t *label, const std::string &text) {
  if (text != lv_label_get_text(label))
    lv_label_set_text(label, text.c_str());
}

inline void show(lv_obj_t *label, bool visible) {
  if (lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN) != visible)
    return;
  if (visible)
    lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
}

inline void set_color(lv_obj_t *label, uint32_t rgb) {
  style::text_color(label, lv_color_hex(rgb), LV_PART_MAIN);
}

// Icon captions in text_22, in text_18 when too wide, and scrolling when even that does not fit in one line
inline void fit_caption(const Widgets &w, const std::string &text) {
  constexpr int32_t MAX_WIDTH = 120;
  const lv_font_t *fonts[] = {lv_obj_get_style_text_font(w.body, LV_PART_MAIN),
                              lv_obj_get_style_text_font(w.text, LV_PART_MAIN)};
  lv_obj_t *caption = w.caption;
  lv_label_set_long_mode(caption, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(caption, LV_SIZE_CONTENT);
  set_text(caption, text);
  for (const lv_font_t *font : fonts) {
    lv_obj_set_style_text_font(caption, font, LV_PART_MAIN);
    lv_obj_update_layout(caption);
    if (lv_obj_get_width(caption) <= MAX_WIDTH)
      return;
  }
  lv_obj_set_width(caption, MAX_WIDTH);
  lv_label_set_long_mode(caption, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
}

inline void apply(int slot, const Widgets &w, const Tile &tile) {
  static Tile shown[5];
  static bool initialised[5]{};
  if (initialised[slot] && shown[slot] == tile)
    return;
  initialised[slot] = true;
  shown[slot] = tile;

  const bool value = tile.kind == KIND_VALUE;
  const bool filled = value && tile.fill != 0;
  style::bg_opa(w.tile, filled ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
  if (filled)
    style::bg_color(w.tile, lv_color_hex(tile.fill), LV_PART_MAIN);

  show(w.icon, tile.kind == KIND_ICON);
  show(w.caption, tile.kind == KIND_ICON);
  if (tile.kind == KIND_ICON) {
    set_text(w.icon, tile.icon);
    set_color(w.icon, tile.color);
    fit_caption(w, tile.text);
  }

  const bool time = tile.kind == KIND_TIME;
  const bool timer = time && !tile.header.empty();
  show(w.time, time);
  if (time) {
    set_text(w.time, tile.text);
    set_color(w.time, tile.time_color);
    // Timer: header, time, state; clock: time, relative day, title
    lv_obj_set_y(w.time, timer ? 34 : 8);
  }

  const bool epg = tile.kind == KIND_EPG;
  show(w.header, tile.kind == KIND_INFO || value || timer || epg);
  lv_obj_set_y(w.header, timer ? 12 : 6);
  set_text(w.header, tile.header);
  set_color(w.header, value ? (filled ? tile.color : 0xABC4D2) : tile.color);

  // Info text below the header; the colour name of a filled value tile in the middle
  const bool compact = tile.kind == KIND_INFO && !tile.note.empty();
  show(w.note, compact || ((time || epg) && !tile.note.empty()));
  show(w.text, compact || (time && !tile.title.empty()) || epg);
  if (compact || time || epg) {
    set_text(w.note, tile.note);
    set_text(w.text, time ? tile.title : tile.text);
    if (epg) {
      // Programme and the next one right below it, up to two lines each
      const lv_font_t *font = lv_obj_get_style_text_font(w.text, LV_PART_MAIN);
      const int32_t line = lv_font_get_line_height(font);
      lv_point_t size;
      lv_text_get_size(&size, tile.text.c_str(), font, 0, 0, 104, LV_TEXT_FLAG_NONE);
      const int32_t lines = std::max<int32_t>(1, std::min<int32_t>(2, (size.y + line - 1) / line));
      // Inside the progress along the edge
      lv_obj_set_x(w.text, 12);
      lv_obj_set_width(w.text, 104);
      lv_obj_set_x(w.note, 12);
      lv_obj_set_width(w.note, 104);
      lv_obj_set_y(w.text, 26);
      lv_obj_set_height(w.text, lines * line);
      const int32_t note_y = 26 + lines * line;
      lv_obj_set_y(w.note, note_y);
      lv_obj_set_height(w.note,
                        std::min<int32_t>(2 * lv_font_get_line_height(lv_obj_get_style_text_font(w.note, LV_PART_MAIN)),
                                          128 - note_y));
    } else {
      lv_obj_set_x(w.text, 6);
      lv_obj_set_width(w.text, 116);
      lv_obj_set_x(w.note, 4);
      lv_obj_set_width(w.note, 120);
      lv_obj_set_y(w.note, !time ? 24 : timer ? 82 : 52);
      lv_obj_set_height(w.note, LV_SIZE_CONTENT);
      lv_obj_set_y(w.text, time ? 70 : 42);
      lv_obj_set_height(w.text, time ? 50 : 80);
    }
  }
  const bool body = (tile.kind == KIND_INFO && !compact) || filled;
  show(w.body, body);
  if (body) {
    set_text(w.body, tile.text);
    set_color(w.body, filled ? tile.color : 0xFFFFFF);
    lv_obj_set_y(w.body, filled ? 50 : 28);
  }

  const bool digits = value && !filled;
  show(w.large, digits && tile.text.size() <= 2);
  show(w.small, digits && tile.text.size() > 2);
  if (digits) {
    lv_obj_t *label = tile.text.size() <= 2 ? w.large : w.small;
    set_text(label, tile.text);
    set_color(label, tile.color);
  }
}

}  // namespace extension
